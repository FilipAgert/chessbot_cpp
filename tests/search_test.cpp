#include "core/board.h"
#include "core/notation_interface.h"
#include "core/zobrist.h"
#include "eval/eval.h"
#include "eval/nnue/implemented.h"
#include "search/TT.h"
#include "search/countermove_history.h"
#include "search/history.h"
#include "search/info.h"
#include "search/killers.h"
#include "search/moveorder.h"
#include "search/parameters.h"
#include "search/searcher.h"
#include "search/state_history.h"
#include "search/time_manager.h"
#include "search/types.h"
#include "tables/egtb.h"
#include "tables/kpk.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <fstream>
#include <gtest/gtest.h>
#include <iostream>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {
using namespace std::chrono_literals;

constexpr int kTableSizeMb = 4;

enum class EvaluationType { Material, NNUE };

std::vector<Move> legal_moves(Board &board) {
    std::array<Move, max_legal_moves> moves;
    const bool white = board.get_turn_color() == Color::WHITE;
    const bool in_check = white ? board.king_checked<true>() : board.king_checked<false>();
    const int count = white ? board.get_moves<full_search, true>(moves, in_check) : board.get_moves<full_search, false>(moves, in_check);
    return {moves.begin(), moves.begin() + count};
}

uint64_t board_hash(const Board &board) { return Zobrist::instance().hash_board(board); }

void push_root(StateStack &stack, const Board &board) { stack.push({board_hash(board), board.get_num_pieces()}); }

Move find_move(const std::vector<Move> &moves, const std::string &uci) {
    const auto it = std::find_if(moves.begin(), moves.end(), [&uci](Move move) { return move.toString() == uci; });
    EXPECT_NE(it, moves.end()) << "Missing legal move " << uci;
    return it == moves.end() ? Move() : *it;
}

class MaterialEval final : public Eval::Eval {
  public:
    int evaluate(const Board &board) override {
        constexpr std::array<int, 7> value = {0, 0, 900, 500, 300, 300, 100};
        int white_score = 0;
        for (PieceType piece : PieceType::ALL) {
            white_score += BitBoard::bitcount(board.get_piece_bb<true>(piece)) * value[piece.v];
            white_score -= BitBoard::bitcount(board.get_piece_bb<false>(piece)) * value[piece.v];
        }
        return board.get_turn_color() == Color::WHITE ? white_score : -white_score;
    }

    void push_move(const HashDelta &, Move, const Board&) override {}
    void pop_move() override {}
    void init(const Board &) override {}
    void reset() override {}
};

struct SearchHarness {
    MaterialEval eval;
    std::unique_ptr<Eval::Eval> nnue_eval;
    TranspositionTable table{kTableSizeMb};
    TimeManager time_manager{{0, 20}};
    std::atomic<bool> stop_requested{false};
    std::vector<InfoMsg> messages;
    std::shared_ptr<Tables::KPKTable> eg_table = std::make_shared<Tables::KPKTable>(Tables::KPKTable());

    Searcher make_searcher(EvaluationType type = EvaluationType::Material){
    return Searcher(get_eval(type),eg_table,table, time_manager, stop_requested, [&](InfoMsg&& msg) {messages.push_back(msg);},SearchSettings{});
    }
    Eval::Eval &get_eval(EvaluationType type) {
        if (type == EvaluationType::Material)
            return eval;
        if (!nnue_eval) {
            nnue_eval = Eval::NNUE::get_embedded_nnue();
            if (!nnue_eval)
                nnue_eval = Eval::NNUE::load_nnue_from_file(Eval::NNUE::base_nnuefile);
            if (!nnue_eval)
                throw std::runtime_error("Unable to load the default NNUE evaluator");
        }
        return *nnue_eval;
    }

    SearchResult get_result(Searcher &searcher) {
        SearchResult result;
        try {
            const RootMove &best = searcher.get_bestmove();
            if (!best.pv.empty())
                result.bestmove = best.pv.front();
            if (best.pv.size() > 1)
                result.pondermove = best.pv[1];
            result.score = best.score != -INF ? best.score : best.prev_score;
        } catch (const std::runtime_error &) {
        }
        return result;
    }

    SearchResult search(Searcher &searcher, const Board &board, int depth, std::optional<long> nodes = std::nullopt,
                        std::optional<int> movetime = std::nullopt) {
        TimeControl tc{1000, 1000, 0, 0, false, false, std::nullopt};
        tc.infinite = !movetime.has_value();
        tc.movetime = movetime;
        time_manager.init_search(tc, board.get_turn_color() == Color::WHITE);
        StateStack stack;
        push_root(stack, board);
        searcher.new_game();
        searcher.search(board, stack, Limits{tc, depth, nodes, false});
        return get_result(searcher);
    }
};

} // namespace

TEST(SearchHistoryTest, HistoryStartsEmptyResetsAndKeepsColorsSeparate) {
    History history;
    EXPECT_EQ(history.get<true>(PieceType::KNIGHT, Square::F3), 0);
    EXPECT_EQ(history.get<false>(PieceType::KNIGHT, Square::F3), 0);

    history.update<true>(PieceType::KNIGHT, Square::F3, 120);
    EXPECT_GT(history.get<true>(PieceType::KNIGHT, Square::F3), 0);
    EXPECT_EQ(history.get<false>(PieceType::KNIGHT, Square::F3), 0);

    history.reset_history();
    EXPECT_EQ(history.get<true>(PieceType::KNIGHT, Square::F3), 0);
}

TEST(SearchHistoryTest, HistoryUpdatesClampAndSaturate) {
    History history;
    history.update<true>(PieceType::PAWN, Square::E4, History::MAX_HISTORY * 2);
    EXPECT_EQ(history.get<true>(PieceType::PAWN, Square::E4), History::MAX_HISTORY);
    history.update<true>(PieceType::PAWN, Square::E4, History::MAX_HISTORY);
    EXPECT_EQ(history.get<true>(PieceType::PAWN, Square::E4), History::MAX_HISTORY);

    history.update<false>(PieceType::ROOK, Square::A8, -History::MAX_HISTORY * 2);
    EXPECT_EQ(history.get<false>(PieceType::ROOK, Square::A8), -History::MAX_HISTORY);
    history.update<false>(PieceType::ROOK, Square::A8, -History::MAX_HISTORY);
    EXPECT_EQ(history.get<false>(PieceType::ROOK, Square::A8), -History::MAX_HISTORY);
}

TEST(CounterMoveHistoryTest, UpdatesAndClearCoverIndependentEntries) {
    CounterMoveHistory history;
    const Move previous("h7h8");
    history.update(previous, PieceType::KNIGHT, Square::F3, 100);
    history.update(Move("a2a3"), PieceType::PAWN, Square::A4, -80);
    EXPECT_GT(history.get(previous, PieceType::KNIGHT, Square::F3), 0);
    EXPECT_LT(history.get(Move("a2a3"), PieceType::PAWN, Square::A4), 0);

    history.clear();
    EXPECT_EQ(history.get(previous, PieceType::KNIGHT, Square::F3), 0);
    EXPECT_EQ(history.get(Move("a2a3"), PieceType::PAWN, Square::A4), 0);
}

TEST(KillerMovesTest, InsertsMostRecentFirstAndDoesNotDuplicate) {
    KillerMoves killers{};
    const Move first("e2e4");
    const Move second("g1f3");
    const Move third("d2d4");

    killers.insert(first);
    killers.insert(second);
    EXPECT_EQ(killers.at(0), second);
    EXPECT_EQ(killers.at(1), first);
    killers.insert(first);
    EXPECT_EQ(killers.at(0), second);
    EXPECT_EQ(killers.at(1), first);

    killers.insert(third);
    EXPECT_EQ(killers.at(0), third);
    EXPECT_EQ(killers.at(1), second);
    EXPECT_TRUE(killers.in_killers(second));
    EXPECT_FALSE(killers.in_killers(first));
    EXPECT_THROW(killers.at(2), std::runtime_error);
}

TEST(StateStackTest, CountsOccurrencesAndRespectsCaptureBoundary) {
    StateStack stack;
    const HashEntry repeated{42, 4};
    stack.push(repeated);
    stack.push({100, 4});
    stack.push(repeated);
    stack.push({200, 3});
    stack.push(repeated);

    EXPECT_EQ(stack.count_elem(repeated), 1);
    EXPECT_FALSE(stack.atleast_num(repeated, 2));
    EXPECT_FALSE(stack.is_repetition(0));
}

TEST(StateStackTest, DetectsTwoPriorOccurrencesAndSearchPathRepetition) {
    StateStack stack;
    const HashEntry repeated{42, 4};
    stack.push(repeated);
    stack.push({100, 4});
    stack.push(repeated);
    stack.push({200, 4});
    stack.push(repeated);

    EXPECT_EQ(stack.count_elem(repeated), 3);
    EXPECT_TRUE(stack.atleast_num(repeated, 3));
    EXPECT_TRUE(stack.is_repetition(3));

    StateStack search_path;
    search_path.push({1, 4});
    search_path.push(repeated);
    search_path.push({2, 4});
    search_path.push(repeated);
    EXPECT_TRUE(search_path.is_repetition(1));
}

TEST(StateStackTest, ResetMakesStackEmpty) {
    StateStack stack;
    stack.push({42, 4});
    stack.reset();
    EXPECT_TRUE(stack.empty());
    EXPECT_EQ(stack.len(), 0);
}

TEST(TranspositionTableTest, StoresProbesAndPreservesBestMoveWithoutReplacementMove) {
    TranspositionTable table(kTableSizeMb);
    const uint64_t hash = 0x123456789ULL;
    const Move best("e2e4");
    table.store(hash, best, 37, Bound::Exact, 8);

    const auto stored = table.get(hash);
    ASSERT_TRUE(stored.has_value());
    EXPECT_EQ(stored->bestmove, best);
    EXPECT_EQ(stored->eval, 37);
    EXPECT_EQ(stored->depth, 8);
    EXPECT_TRUE(stored->is_exact());
    EXPECT_TRUE(stored->is_valid_move());
    EXPECT_TRUE(table.is_useable_entry(*stored, 8));
    EXPECT_FALSE(table.is_useable_entry(*stored, 9));

    table.store(hash, Move(), 41, Bound::LB, 9);
    const auto updated = table.get(hash);
    ASSERT_TRUE(updated.has_value());
    EXPECT_EQ(updated->bestmove, best);
    EXPECT_EQ(updated->eval, 41);
    EXPECT_TRUE(updated->is_lb());
}

TEST(TranspositionTableTest, TracksMissesCollisionsAndClearsCounters) {
    TranspositionTable table(kTableSizeMb);
    const uint64_t first_hash = (uint64_t(0x1234) << 48) | 0x1234;
    const uint64_t collision_hash = first_hash | (uint64_t(1) << 63);
    table.store(first_hash, Move("e2e4"), 10, Bound::Exact, 4);

    ASSERT_FALSE(table.get(collision_hash).has_value());
    EXPECT_EQ(table.hits, 0);
    EXPECT_EQ(table.misses, 1);
    EXPECT_EQ(table.collisions, 1);

    table.clear();
    EXPECT_FALSE(table.get(first_hash).has_value());
    EXPECT_EQ(table.writes, 0);
    EXPECT_EQ(table.hits, 0);
    EXPECT_EQ(table.misses, 1);
    EXPECT_EQ(table.collisions, 0);
    EXPECT_EQ(table.age, 0);
    EXPECT_EQ(table.load_factor(), 0);
}

TEST(TranspositionTableTest, RetainsCollidingEntriesAndReplacesByDepthAndAge) {
    TranspositionTable table(kTableSizeMb);
    const uint64_t first_hash = 0x1234;
    const uint64_t second_hash = first_hash | (uint64_t(1) << 63);
    const Move first_move("e2e4");
    const Move second_move("d2d4");

    table.store(first_hash, first_move, 10, Bound::Exact, 8);
    table.store(second_hash, second_move, 20, Bound::LB, 6);
    ASSERT_EQ(table.get(first_hash)->bestmove, first_move);
    ASSERT_EQ(table.get(second_hash)->bestmove, second_move);

    table.increment_age();
    table.increment_age();
    table.store(second_hash, second_move, 30, Bound::Exact, 7);
    ASSERT_EQ(table.get(second_hash)->eval, 30);
    ASSERT_EQ(table.get(first_hash)->bestmove, first_move);

    table.reset_age();
    EXPECT_EQ(table.age, 0);
}

TEST(TranspositionTableTest, MoveOperationsTransferOwnershipAndRemainUsable) {
    TranspositionTable source(kTableSizeMb);
    const uint64_t hash = 0x987654321ULL;
    const Move move("g1f3");
    source.store(hash, move, 17, Bound::UB, 5);

    TranspositionTable moved(std::move(source));
    ASSERT_TRUE(moved.get(hash).has_value());
    EXPECT_EQ(moved.get(hash)->bestmove, move);

    TranspositionTable destination(kTableSizeMb);
    destination = std::move(moved);
    ASSERT_TRUE(destination.get(hash).has_value());
    EXPECT_EQ(destination.get(hash)->eval, 17);
    destination.clear();
    EXPECT_FALSE(destination.get(hash).has_value());
}

TEST(PVMovesTest, BuildsPvAcrossPlyAndRestoresBoardAndStateStack) {
    Board board;
    ASSERT_TRUE(board.read_fen(NotationInterface::starting_FEN()));
    const Board original = board;
    StateStack stack;
    push_root(stack, board);
    const int original_stack_size = stack.len();

    const Move first(Square::E2, Square::E4, Move::MOVEFLAG_pawn_double_push);
    const auto first_info = board.do_move<true>(first);
    const Move second(Square::E7, Square::E5, Move::MOVEFLAG_pawn_double_push);
    const auto second_info = board.do_move<false>(second);
    board.undo_move<false>(second_info, second);
    board.undo_move<true>(first_info, first);

    std::array<PVMoves, 2> pv;
    pv[1].update(second, nullptr);
    pv[0].update(first, &pv[1]);
    ASSERT_EQ(pv[0].length, 2);
    EXPECT_EQ(pv[0].moves[0], first);
    EXPECT_EQ(pv[0].moves[1], second);
    EXPECT_EQ(std::vector<Move>(pv[0].begin(), pv[0].end()), (std::vector<Move>{first, second}));
    EXPECT_EQ(board, original);
    EXPECT_EQ(stack.len(), original_stack_size);
    EXPECT_EQ(stack.top().hash, board_hash(original));
}

TEST(PVMovesTest, DoesNotCopyMovesFromAnEmptyChildPv) {
    Board board;
    ASSERT_TRUE(board.read_fen(NotationInterface::starting_FEN()));
    StateStack stack;
    push_root(stack, board);
    const Move first(Square::E2, Square::E4, Move::MOVEFLAG_pawn_double_push);
    const auto info = board.do_move<true>(first);
    board.undo_move<true>(info, first);

    const Board original = board;
    std::array<PVMoves, 2> pv;
    pv[0].update(first, &pv[1]);
    ASSERT_EQ(pv[0].length, 1);
    EXPECT_EQ(pv[0].begin()[0], first);
    EXPECT_EQ(board, original);
    EXPECT_EQ(stack.len(), 1);
}

TEST(MovePickerTest, ReturnsEveryStartPositionMoveExactlyOnce) {
    Board board;
    ASSERT_TRUE(board.read_fen(NotationInterface::starting_FEN()));
    History history;
    CounterMoveHistory countermove_history;
    KillerMoves killers{};
    std::array<Move, max_legal_moves> moves;
    std::array<MoveOrder::MoveScore, max_legal_moves> scores;
    long generated = 0;
    std::vector<Move> picked_moves;
    {
        MoveOrder::MovePicker<true> picker(MoveOrder::MoveGenContext{moves, scores, board, std::nullopt, killers, countermove_history, Move(), history, false},
                                           generated);
        while (auto picked = picker.next<false>())
            picked_moves.push_back(picked->second.move);
    }

    EXPECT_EQ(picked_moves.size(), 20);
    EXPECT_EQ(generated, 20);
    EXPECT_EQ(std::set<uint16_t>([&] {
                  std::set<uint16_t> result;
                  for (Move move : picked_moves)
                      result.insert(move.data);
                  return result;
              }())
                  .size(),
              picked_moves.size());
    for (Move move : picked_moves)
        EXPECT_TRUE(board.is_move_legal_expensive(move)) << move.toString();
}

TEST(MovePickerTest, PrioritizesLegalTtAndKillerMovesWithoutDuplicates) {
    Board board;
    ASSERT_TRUE(board.read_fen(NotationInterface::starting_FEN()));
    const auto legal = legal_moves(board);
    const Move tt_move = find_move(legal, "e2e4");
    const Move killer_move = find_move(legal, "g1f3");
    History history;
    CounterMoveHistory countermove_history;
    KillerMoves killers{};
    killers.insert(killer_move);
    std::array<Move, max_legal_moves> moves;
    std::array<MoveOrder::MoveScore, max_legal_moves> scores;
    long generated = 0;
    std::vector<Move> picked_moves;
    {
        MoveOrder::MovePicker<true> picker(MoveOrder::MoveGenContext{moves, scores, board, tt_move, killers, countermove_history, Move(), history, false},
                                           generated);
        while (auto picked = picker.next<false>())
            picked_moves.push_back(picked->second.move);
    }

    ASSERT_FALSE(picked_moves.empty());
    EXPECT_EQ(picked_moves.front(), tt_move);
    EXPECT_EQ(std::count(picked_moves.begin(), picked_moves.end(), tt_move), 1);
    EXPECT_EQ(std::count(picked_moves.begin(), picked_moves.end(), killer_move), 1);
    EXPECT_EQ(picked_moves[1], killer_move);
}

TEST(MovePickerTest, CapturesOnlyModeReturnsCapturesAndSupportsNonDestructiveSelection) {
    Board board;
    ASSERT_TRUE(board.read_fen("4k3/8/8/3p4/4P3/8/8/4K3 w - - 0 1"));
    History history;
    CounterMoveHistory countermove_history;
    std::array<Move, max_legal_moves> moves;
    std::array<MoveOrder::MoveScore, max_legal_moves> scores;
    long generated = 0;
    std::vector<Move> captures;
    {
        MoveOrder::MovePicker<true> picker(
            MoveOrder::MoveGenContext{moves, scores, board, std::nullopt, KillerMoves{}, countermove_history, Move(), history, false}, generated);
        while (auto picked = picker.next<false>(false))
            captures.push_back(picked->second.move);
    }

    ASSERT_EQ(captures.size(), 1);
    EXPECT_EQ(captures.front().toString(), "e4d5");
    EXPECT_TRUE(board.is_move_capture(captures.front()));
    EXPECT_EQ(generated, 1);
}

TEST(MoveOrderTest, SeeValuesSimplePawnCaptureAndMoveScoreCategories) {
    Board board;
    ASSERT_TRUE(board.read_fen("4k3/8/8/3p4/4P3/8/8/4K3 w - - 0 1"));
    const auto captures = legal_moves(board);
    const Move capture = find_move(captures, "e4d5");
    const auto [score, quiet] = MoveOrder::see_bb<true>(capture, board);
    EXPECT_EQ(score, 100);
    EXPECT_FALSE(quiet);

    const auto tt_score = MoveOrder::make_score(0, MoveOrder::ScoreType::TT);
    const auto quiet_score = MoveOrder::make_score(0, MoveOrder::ScoreType::QUIET_SAFE);
    EXPECT_EQ(MoveOrder::get_movetype(tt_score), MoveOrder::ScoreType::TT);
    EXPECT_GT(tt_score, quiet_score);
}

TEST(TimeManagerSearchTest, InfiniteSearchDoesNotStopUntilExplicitlyJoined) {
    TimeManager manager({0, 20});
    TimeControl tc{100, 100, 0, 0, false, false, std::nullopt};
    tc.infinite = true;
    manager.init_search(tc, true);
    std::this_thread::sleep_for(15ms);
    EXPECT_FALSE(manager.get_should_stop());
    manager.stop_and_join();
    EXPECT_TRUE(manager.get_should_stop());
}

TEST(TimeManagerSearchTest, MovetimeLimitStopsWithinTolerance) {
    TimeManager manager({0, 20});
    TimeControl tc{1000, 1000, 0, 0, false, false, 20};
    manager.init_search(tc, true);

    const auto deadline = std::chrono::steady_clock::now() + 500ms;
    while (!manager.get_should_stop() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(2ms);
    EXPECT_TRUE(manager.get_should_stop());
    manager.stop_and_join();
}

TEST(TimeManagerSearchTest, PonderHitStartsClockAndEventuallyStops) {
    TimeManager manager({0, 20});
    TimeControl tc{1000, 1000, 0, 0, false, false, std::nullopt};
    tc.ponder = true;
    manager.init_search(tc, true);
    EXPECT_TRUE(manager.is_pondering());
    std::this_thread::sleep_for(15ms);
    EXPECT_FALSE(manager.get_should_stop());

    manager.ponderhit();
    EXPECT_FALSE(manager.is_pondering());
    const auto deadline = std::chrono::steady_clock::now() + 500ms;
    while (!manager.get_should_stop() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(2ms);
    EXPECT_TRUE(manager.get_should_stop());
    manager.stop_and_join();
}

TEST(SearcherTest, DepthSearchReturnsLegalMoveAndPublishesConsistentPv) {
    SearchHarness harness;
    Searcher searcher = harness.make_searcher();
    Board board;
    ASSERT_TRUE(board.read_fen(NotationInterface::starting_FEN()));
    const Board original = board;

    const SearchResult result = harness.search(searcher, board, 3);
    ASSERT_TRUE(result.bestmove.has_value());
    EXPECT_TRUE(board.is_move_legal_expensive(*result.bestmove));
    EXPECT_EQ(board, original);
    ASSERT_FALSE(harness.messages.empty());

    const auto info = std::find_if(harness.messages.rbegin(), harness.messages.rend(), [](const InfoMsg &msg) { return !msg.stringmsg; });
    ASSERT_NE(info, harness.messages.rend());
    ASSERT_FALSE(info->pv.empty());
    EXPECT_EQ(info->pv.front(), *result.bestmove);
    EXPECT_GT(info->depth, 0);

    Board pv_board = board;
    bool white = pv_board.get_turn_color() == Color::WHITE;
    for (Move move : info->pv) {
        ASSERT_TRUE(pv_board.is_move_legal_expensive(move)) << move.toString();
        if (white) {
            pv_board.do_move<true>(move);
        } else {
            pv_board.do_move<false>(move);
        }
        white = !white;
    }

    if (result.pondermove) {
        ASSERT_GE(info->pv.size(), 2);
        EXPECT_EQ(*result.pondermove, info->pv[1]);
        Board after_best = board;
        const Move best = *result.bestmove;
        if (after_best.get_turn_color() == Color::WHITE)
            after_best.do_move<true>(best);
        else
            after_best.do_move<false>(best);
        EXPECT_TRUE(after_best.is_move_legal_expensive(*result.pondermove));
    }
}

TEST(SearcherTest, SupportsBlackToMove) {
    SearchHarness harness;
    Searcher searcher = harness.make_searcher();
    Board board;
    ASSERT_TRUE(board.read_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR b KQkq - 0 1"));

    const SearchResult result = harness.search(searcher, board, 2);
    ASSERT_TRUE(result.bestmove.has_value());
    EXPECT_TRUE(board.is_move_legal_expensive(*result.bestmove));
}

TEST(SearcherTest, CheckmateAndStalemateReturnNoMoveAndDiagnosticInfo) {
    for (const std::string fen : {"7k/6Q1/6K1/8/8/8/8/8 b - - 0 1", "7k/5Q2/6K1/8/8/8/8/8 b - - 0 1"}) {
        SearchHarness harness;
        Searcher searcher = harness.make_searcher();
        Board board;
        ASSERT_TRUE(board.read_fen(fen));
        const SearchResult result = harness.search(searcher, board, 2);
        EXPECT_FALSE(result.bestmove.has_value());
        ASSERT_FALSE(harness.messages.empty());
        EXPECT_TRUE(harness.messages.back().stringmsg);
    }
}

TEST(SearcherTest, OneLegalMovePositionReturnsTheOnlyLegalMove) {
    SearchHarness harness;
    Searcher searcher = harness.make_searcher();
    Board board;
    ASSERT_TRUE(board.read_fen("8/7k/8/1P2Q1B1/8/P1K5/8/1B6 b - - 165 83"));
    const auto moves = legal_moves(board);
    ASSERT_EQ(moves.size(), 1);

    const SearchResult result = harness.search(searcher, board, 2);
    ASSERT_TRUE(result.bestmove.has_value());
    EXPECT_EQ(*result.bestmove, moves.front());
}

TEST(SearcherTest, FindsMateInOne) {
    SearchHarness harness;
    Searcher searcher = harness.make_searcher();
    Board board;
    ASSERT_TRUE(board.read_fen("7k/8/5KQ1/8/8/8/8/8 w - - 0 1"));

    const SearchResult result = harness.search(searcher, board, 3);
    ASSERT_TRUE(result.bestmove.has_value());
    EXPECT_GT(result.score, Eval::MATE_SCORE - 256);
    ASSERT_TRUE(board.is_move_legal_expensive(*result.bestmove));
    board.do_move<true>(*result.bestmove);
    EXPECT_TRUE(board.king_checked<false>());
    EXPECT_TRUE(legal_moves(board).empty());
}

TEST(SearcherTest, FindsPublishedMatesInOneThroughSix) {
    struct MateTest {
        const char *fen;
        int mate_number;
        const char *puzzle_id;
    };

    // Source vectors: https://lichess.org/training/<puzzle_id>
    const MateTest mates[] = {
        {"4b3/2r1k2p/1p5R/p2Kpp2/8/1BP1P1P1/P4P2/8 b - - 5 40", 1, "o5HAM"},
        {"5rk1/R4p1p/1p4p1/2p5/P1Q1b3/4Pq2/1P5P/3R1BK1 b - - 1 31", 1, "D5oqr"},
        {"5r1k/pb5B/1p1p3Q/3q2p1/8/1P6/P5PP/6RK w - - 0 31", 2, "4bhTX"},
        {"r3kbnr/1Q3p1p/p3p1p1/2p1q3/3p4/1P3B1P/P5P1/n4K1R w kq - 0 22", 2, "AQmIp"},
        {"8/3Q1p1k/5q1b/3p4/3Pp3/P3P1pP/4R1P1/6K1 b - - 3 34", 3, "GprCK"},
        {"r1b5/1p4k1/p2q1r2/3Pbp1Q/P7/7R/6PP/R6K w - - 0 29", 3, "oDT3h"},
        {"r3k1nr/pp1nb1pp/4Q3/6N1/3P1B2/2P1P3/P3KPPP/1q6 w kq - 2 16", 4, "AEJov"},
        {"6k1/1bp4p/1p1r1B2/p4p2/P4P2/2P5/3q1QPP/6K1 w - - 2 35", 5, "S3GCU"},
        {"2r5/5p1k/p3pBp1/1p4QP/3Pp3/4P2P/7q/4K3 w - - 3 32", 5, "NIBnK"},
        {"r1bq2k1/6p1/p2bprB1/1p4pR/3P4/2P5/5PPP/R2Q2K1 w - - 0 22", 6, "64I7t"},
    };

    for (const MateTest &mate : mates) {
        SCOPED_TRACE(mate.puzzle_id);
        SearchHarness harness;
        Searcher searcher = harness.make_searcher();
        Board board;
        ASSERT_TRUE(board.read_fen(mate.fen)) << mate.puzzle_id;

        const SearchResult result = harness.search(searcher, board, 2 * mate.mate_number + 2);
        ASSERT_TRUE(result.bestmove.has_value()) << mate.puzzle_id;
        EXPECT_GT(result.score, Eval::MATE_SCORE - 512) << mate.puzzle_id;
        const auto moves_to_mate = Eval::moves_to_mate(result.score);
        ASSERT_TRUE(moves_to_mate.has_value()) << mate.puzzle_id;
        EXPECT_EQ(std::abs(*moves_to_mate), mate.mate_number) << mate.puzzle_id;

        ASSERT_FALSE(harness.messages.empty()) << mate.puzzle_id;
        const auto info = std::find_if(harness.messages.rbegin(), harness.messages.rend(), [](const InfoMsg &msg) { return !msg.stringmsg; });
        ASSERT_NE(info, harness.messages.rend()) << mate.puzzle_id;
        ASSERT_FALSE(info->pv.empty()) << mate.puzzle_id;
        EXPECT_EQ(info->pv.front(), *result.bestmove) << mate.puzzle_id;
    }
}

TEST(SearcherTest, FindsLowMaterialStalemates) {
    const std::array<std::string, 4> stalemates = {
        "8/8/8/8/8/8/2Q5/k1K5 b - - 0 1",
        "8/8/8/8/8/8/1R6/k1K5 b - - 0 1",
        "8/8/8/8/8/8/8/kBK5 b - - 0 1",
        "8/8/8/8/8/2N5/8/k1K5 b - - 0 1",
    };

    for (const std::string &fen : stalemates) {
        SCOPED_TRACE(fen);
        SearchHarness harness;
        Searcher searcher = harness.make_searcher();
        Board board;
        ASSERT_TRUE(board.read_fen(fen));
        ASSERT_FALSE(board.king_checked<false>());
        EXPECT_TRUE(legal_moves(board).empty());

        const SearchResult result = harness.search(searcher, board, 3);
        EXPECT_FALSE(result.bestmove.has_value());
        ASSERT_FALSE(harness.messages.empty());
        EXPECT_TRUE(harness.messages.back().stringmsg);
    }
}

TEST(SearcherTest, Arasan2026SuiteFixedTimeNNUETest) {
    std::ifstream suite("tests/testdata/arasan2026_uci.txt");
    ASSERT_TRUE(suite.is_open());

    SearchHarness harness;
    Searcher searcher = harness.make_searcher(EvaluationType::NNUE);
    int positions = 0;
    int matches = 0;
    std::string line;
    while (std::getline(suite, line)) {
        if (line.empty())
            continue;
        const size_t first = line.find('|');
        const size_t second = line.find('|', first + 1);
        const size_t third = line.find('|', second + 1);
        ASSERT_NE(first, std::string::npos);
        ASSERT_NE(second, std::string::npos);
        ASSERT_NE(third, std::string::npos);

        const std::string id = line.substr(0, first);
        const std::string fen = line.substr(first + 1, second - first - 1);
        const std::string expected = line.substr(second + 1, third - second - 1);

        Board board;
        ASSERT_TRUE(board.read_fen(fen)) << id;
        
        
        harness.table.clear();
        harness.get_eval(EvaluationType::NNUE).init(board);
        const SearchResult result = harness.search(searcher, board, MAX_PLY, std::nullopt, 30);
        ++positions;
        if (!result.bestmove.has_value())
            continue;

        ASSERT_TRUE(board.is_move_legal_expensive(*result.bestmove)) << id;
        if (result.bestmove->toString() == expected)
            ++matches;
    }

    EXPECT_EQ(positions, 197);
    std::cout << "Arasan 2026 NNUE: " << matches << "/" << positions << " best moves found at 30 ms per position\n";
    EXPECT_GE(matches, 12);
}

TEST(SearcherTest, TakesAnAvailableFreeCapture) {
    SearchHarness harness;
    Searcher searcher = harness.make_searcher();
    Board board;
    ASSERT_TRUE(board.read_fen("4k3/8/8/3p4/4P3/8/8/4K3 w - - 0 1"));

    const SearchResult result = harness.search(searcher, board, 1);
    ASSERT_TRUE(result.bestmove.has_value());
    EXPECT_EQ(result.bestmove->toString(), "e4d5");
}

TEST(SearcherTest, StopAndNodeLimitStillReturnLegalFallbackMove) {
    {
        SearchHarness harness;
        Searcher searcher = harness.make_searcher();
        Board board;
        ASSERT_TRUE(board.read_fen(NotationInterface::starting_FEN()));
        harness.stop_requested = true;
        const SearchResult result = harness.search(searcher, board, 4);
        ASSERT_TRUE(result.bestmove.has_value());
        EXPECT_TRUE(board.is_move_legal_expensive(*result.bestmove));
    }
    {
        SearchHarness harness;
        Searcher searcher = harness.make_searcher();
        Board board;
        ASSERT_TRUE(board.read_fen(NotationInterface::starting_FEN()));
        const SearchResult result = harness.search(searcher, board, 4, 1);
        ASSERT_TRUE(result.bestmove.has_value());
        EXPECT_TRUE(board.is_move_legal_expensive(*result.bestmove));
    }
}

TEST(SearcherTest, AspirationSettingsAndWarmTranspositionTableKeepResultLegal) {
    SearchHarness harness;
    SearchSettings settings;
    settings.enable_aspiration = false;
    Searcher searcher(
        harness.eval, harness.eg_table, harness.table, harness.time_manager, harness.stop_requested, [&harness](InfoMsg &&msg) { harness.messages.push_back(std::move(msg)); },
        settings);
    Board board;
    ASSERT_TRUE(board.read_fen(NotationInterface::starting_FEN()));

    const SearchResult first = harness.search(searcher, board, 3);
    ASSERT_TRUE(first.bestmove.has_value());
    EXPECT_TRUE(board.is_move_legal_expensive(*first.bestmove));

    SearchSettings updated_settings;
    updated_settings.enable_aspiration = true;
    updated_settings.reduction_offset = 0.9F;
    updated_settings.reduction_mult = 0.65F;
    searcher.set_settings(std::move(updated_settings));
    const SearchResult second = harness.search(searcher, board, 3);
    ASSERT_TRUE(second.bestmove.has_value());
    EXPECT_TRUE(board.is_move_legal_expensive(*second.bestmove));
    EXPECT_FALSE(harness.messages.empty());
}

TEST(SearcherTest, PonderingWaitsForPonderhitThenReturnsConsistentMoves) {
    SearchHarness harness;
    std::atomic<int> info_count{0};
    Searcher searcher(
        harness.eval, harness.eg_table,harness.table, harness.time_manager, harness.stop_requested,
        [&harness, &info_count](InfoMsg &&msg) {
            harness.messages.push_back(std::move(msg));
            info_count.fetch_add(1);
        },
        SearchSettings{});
    Board board;
    ASSERT_TRUE(board.read_fen(NotationInterface::starting_FEN()));
    TimeControl tc{1000, 1000, 0, 0, false, false, std::nullopt};
    tc.ponder = true;
    harness.time_manager.init_search(tc, true);
    StateStack stack;
    push_root(stack, board);

    std::optional<SearchResult> result;
    std::atomic<bool> returned{false};
    std::thread worker([&] {
        searcher.search(board, stack, Limits{tc, 2, std::nullopt, true});
        result = harness.get_result(searcher);
        returned = true;
    });
    const auto info_deadline = std::chrono::steady_clock::now() + 2s;
    while (info_count.load() == 0 && std::chrono::steady_clock::now() < info_deadline)
        std::this_thread::sleep_for(1ms);
    const bool reported_info = info_count.load() > 0;
    const bool waited_for_ponderhit = !returned.load();
    searcher.ponderhit();
    worker.join();

    EXPECT_TRUE(reported_info);
    EXPECT_TRUE(waited_for_ponderhit);
    EXPECT_TRUE(returned.load());
    ASSERT_TRUE(result.has_value());
    ASSERT_TRUE(result->bestmove.has_value());
    EXPECT_TRUE(board.is_move_legal_expensive(*result->bestmove));
    if (result->pondermove) {
        ASSERT_TRUE(harness.messages.back().pv.size() >= 2);
        EXPECT_EQ(*result->pondermove, harness.messages.back().pv[1]);
    }
}

TEST(SearchPublicTypesTest, BoundValuesAndSearchDefaultsRemainWellFormed) {
    EXPECT_EQ(static_cast<uint8_t>(Bound::Invalid), 0);
    EXPECT_EQ(static_cast<uint8_t>(Bound::LB), 1);
    EXPECT_EQ(static_cast<uint8_t>(Bound::UB), 2);
    EXPECT_EQ(static_cast<uint8_t>(Bound::Exact), 3);
    EXPECT_EQ(static_cast<uint8_t>(Bound::Timeout), 4);
    EXPECT_EQ(SearchSettings{}.initial_aspiration_window, Parameters::ASPIRATION_WINDOW);
    EXPECT_EQ(SearchSettings{}.nullmove_r, Parameters::NULLMOVE_R);

    InfoMsg info;
    EXPECT_TRUE(info.pv.empty());
    EXPECT_EQ(info.depth, 0);
    EXPECT_FALSE(info.stringmsg);
}
