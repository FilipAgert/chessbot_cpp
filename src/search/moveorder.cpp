// Copyright 2025 Filip Agert
#include "search/moveorder.h"
#include "bitboard.h"
#include "core/board.h"
#include "core/move.h"
#include "killers.h"
#include "movegen.h"
#include "piece.h"
#include "utils/constants.h"
#include <algorithm>
#include <array>
namespace MoveOrder {
template <bool is_white> int16_t see(int to, Board &board) {
    // here: Gather all friendly pieces which can attack this one.
    std::optional<Move> move = board.get_smallest_attacking_move<is_white, pieces::pawn>(to);
    int16_t value = 0;
    if (move) {
        assert(move.value().is_valid());
        RestoreMoveInfo info = board.do_move<is_white>(move.value());

        uint8_t captured = move.value().flag != moveflag::MOVEFLAG_pawn_ep_capture ? info.captured : pieces::pawn;
        assert(info.captured <= 6);
        int16_t promoscore = move.value().is_promotion() ? moveorder_piecevals[move.value().get_promotion()] - moveorder_piecevals[pieces::pawn] : 0;
        value = std::max(0, moveorder_piecevals[captured] + promoscore - see<!is_white>(to, board));
        board.undo_move<is_white>(info, move.value());
    }
    return value;
}

template <bool is_white> std::pair<int16_t, bool> see_bb(Move move, Board &board) {
    uint8_t captured = move.flag != moveflag::MOVEFLAG_pawn_ep_capture ? board.get_piece_at(move.target).get_type() : pieces::pawn;
    uint8_t moved = board.get_piece_at(move.source).get_type();
    uint8_t piece_on_square = !move.is_promotion() ? moved : move.get_promotion();
    int16_t promoscore = move.is_promotion() ? moveorder_piecevals[move.get_promotion()] - moveorder_piecevals[pieces::pawn] : 0;
    int16_t value = moveorder_piecevals[captured] + promoscore;

    // SEE-loop: Start from pawns: compute atk bb. If any
    BB occupancy = (board.occupancy() ^ BitBoard::one_high(move.source)) &
                   ~(move.flag == moveflag::MOVEFLAG_pawn_ep_capture ? BitBoard::one_high(move.target + (is_white ? (-8) : 8)) : 0);
    BB queens = board.get_piece_bb(pieces::queen);
    BB rooks = board.get_piece_bb(pieces::rook) | queens;
    BB bishops = board.get_piece_bb(pieces::bishop) | queens;

    BB attackers = (movegen::get_atk_bb<false>(move.target, 0, pieces::pawn) & board.get_piece_bb<true>(pieces::pawn)) |
                   (movegen::get_atk_bb<true>(move.target, 0, pieces::pawn) & board.get_piece_bb<false>(pieces::pawn)) |
                   (movegen::get_atk_bb<true>(move.target, 0, pieces::knight) & board.get_piece_bb(pieces::knight)) |
                   (movegen::get_atk_bb<true>(move.target, 0, pieces::king) & (board.get_piece_bb(pieces::king))) |
                   (movegen::get_atk_bb<true>(move.target, occupancy, pieces::bishop) & bishops) |
                   (movegen::get_atk_bb<true>(move.target, occupancy, pieces::rook) & rooks);

    attackers &= occupancy;
    BB stm_occ[2] = {board.occupancy<false>() & occupancy, board.occupancy<true>() & occupancy};
    bool stm = !is_white;
    // exit early if no enemy attackers.
    if (!(attackers & stm_occ[stm]))
        return {value, board.is_move_quiet(move)};

    int16_t gain[32];

    int row = NotationInterface::row(move.target);
    gain[0] = value;
    int turn = 1;
    for (; turn < 32; turn++, stm = !stm) {
        BB our_attackers = attackers & stm_occ[stm];
        if (!our_attackers)
            break;

        uint8_t next_piece = 0;
        int16_t capture_val = moveorder_piecevals[piece_on_square];
        BB lsb = 0;

        for (uint8_t p : {pieces::pawn, pieces::knight, pieces::bishop, pieces::rook, pieces::queen, pieces::king}) {
            BB subset = our_attackers & board.get_piece_bb(p, stm ? pieces::white : pieces::black);
            if (subset) {
                if (p == pieces::king && (attackers & stm_occ[!stm])) {
                    // Opponent still has attackers, king cannot capture!
                    next_piece = 0;
                } else {
                    lsb = BitBoard::clear_lsb(subset) ^ subset;
                    next_piece = p;
                }
                break;
            }
        }
        if (!next_piece)
            break;
        // promotion.
        if (next_piece == pieces::pawn && (row == 0 || row == 7)) {
            capture_val += moveorder_piecevals[pieces::queen] - moveorder_piecevals[pieces::pawn];
            next_piece = pieces::queen;
        }

        gain[turn] = capture_val - gain[turn - 1];
        // exit early.
        // if we were in the red, and this capture still has us in the red, there is no point in us continuing,
        // since we wouldn't take this exchange anyway (stack unwinding later).
        // if (std::max<int16_t>(-gain[turn - 1], gain[turn]) < 0) {
        //     turn++;
        //     break;
        // }

        occupancy ^= lsb;
        stm_occ[stm] ^= lsb;
        // only recompute attackers if the piece moved changed anything.
        if (next_piece == pieces::pawn || next_piece == pieces::bishop || next_piece == pieces::queen) {
            attackers |= movegen::get_atk_bb<true>(move.target, occupancy, pieces::bishop) & bishops;
        }
        if (next_piece == pieces::rook || next_piece == pieces::queen) {
            attackers |= movegen::get_atk_bb<true>(move.target, occupancy, pieces::rook) & rooks;
        }
        attackers &= occupancy;

        piece_on_square = next_piece;
    }
    // stack unwinding:
    // players can decide to stop trading early if it benefits them.
    while (--turn > 0) {
        gain[turn - 1] = -std::max<int16_t>(-gain[turn - 1], gain[turn]);
    }

    return {gain[0], board.is_move_quiet(move)};
}

template <bool is_white> std::pair<int16_t, bool> see(Move move, Board &board) {
    RestoreMoveInfo info = board.do_move<is_white>(move);
    // TODO: Do not build hash delta here. maybe template parameter.
    uint8_t captured = move.flag != moveflag::MOVEFLAG_pawn_ep_capture ? info.captured : pieces::pawn;

    int16_t promoscore = move.is_promotion() ? moveorder_piecevals[move.get_promotion()] - moveorder_piecevals[pieces::pawn] : 0;
    int16_t value = moveorder_piecevals[captured] + promoscore - see<!is_white>(move.target, board);
    board.undo_move<is_white>(info, move);
    return {value, true};
}

template <bool is_white>
void move_heuristics(std::array<Move, max_legal_moves> &moves, std::array<MoveScore, max_legal_moves> &scores, size_t num_moves, Board &board,
                     std::optional<Move> tt_move, const History &history, const KillerMoves killers) {
    for (size_t m = 0; m < num_moves; m++) {
        Move move = moves[m];
        if (tt_move && move == *tt_move) {
            scores[m] = make_score(0, ScoreType::TT);
            continue;
        }
        int16_t score = 0;
        uint8_t flag;
        auto [SEE, is_loud] = see<is_white>(moves[m], board);
        if (is_loud) {
            if (SEE > 0)
                flag = ScoreType::SEE;
            else if (SEE == 0)
                flag = ScoreType::SEE_NEUTRAL;
            else
                flag = ScoreType::SEE_BAD;
            score = SEE;
        } else {
            score = history.get<is_white>(board.get_piece_at(move.source).get_type(), move.target);
            if (SEE >= 0) {
                flag = ScoreType::QUIET_SAFE;
            } else {
                flag = ScoreType::QUIET_UNSAFE;
            }
            if (killers.in_killers(moves[m])) {
                flag |= ScoreType::KILLER;
                // or equal so we can order with killer move within the respective move type.
            }
        }
        scores[m] = make_score(score, flag);
    }
}
template <bool ascending>
void partial_move_sort(std::array<Move, max_legal_moves> &moves, std::array<MoveOrder::MoveScore, max_legal_moves> &scores, size_t start, size_t num_moves) {
    if (start >= num_moves)
        return;

    std::array<size_t, max_legal_moves> indices;
    std::ranges::iota(indices.begin() + start, indices.begin() + num_moves, start);

    std::sort(indices.begin() + start, indices.begin() + num_moves, [&](size_t a, size_t b) {
        if constexpr (ascending)
            return scores[a] < scores[b];
        else
            return scores[a] > scores[b];
    });

    std::array<Move, max_legal_moves> temp_moves;
    std::array<MoveScore, max_legal_moves> temp_scores;

    for (size_t i = start; i < num_moves; ++i) {
        temp_moves[i] = moves[indices[i]];
        temp_scores[i] = scores[indices[i]];
    }

    for (size_t i = start; i < num_moves; ++i) {
        moves[i] = temp_moves[i];
        scores[i] = temp_scores[i];
    }
}

using next_val = std::pair<uint8_t, PickedMove>;
template <bool is_white> template <bool destructive> std::optional<next_val> MovePicker<is_white>::next(bool gen_all) {
    ASSUME(state <= MovePickerState::DONE && state >= MovePickerState::TT_MOVE);
    switch (state) {
    case (MovePicker::MovePickerState::TT_MOVE): {
        state = MovePickerState::GEN_CAPTURES;
        // only one TT move.
        if (tt_move && (gen_all || !board.is_move_quiet(*tt_move)) && board.is_move_pseudolegal<is_white>(*tt_move) &&
            board.is_move_legal_assume_pseudolegal<is_white>(*tt_move)) {
            return std::make_optional<next_val>(moves_done_++, PickedMove{*tt_move, make_score(0, ScoreType::TT)});
        }
        [[fallthrough]];
    }
    case (MovePicker::MovePickerState::GEN_CAPTURES): {
        if (!generated_captures) {
            generated_captures = true;
            num_captures = board.get_moves<non_quiet_search, is_white>(moves_work, in_check);
            see_bad_start = num_captures;
            for (size_t i = 0; i < num_captures; i++) {
                Move move = moves_work[i];
#ifndef NDEBUG
                if (board.is_move_quiet(move)) {
                    num_captures = board.get_moves<non_quiet_search, is_white>(moves_work, in_check);
                }
                assert(!board.is_move_quiet(move));
#endif
                if (tt_move && *tt_move == move) {
                    // we already checked this. Remove it.
                    moves_work[i] = moves_work[num_captures - 1]; // take last move and fill position of tt-move.
                    num_captures--;
                    i--;
                    continue; // recheck.
                }
                auto [score, _] = see_bb<is_white>(move, board);
                uint8_t flag = 0;
                if (score > 0)
                    flag = ScoreType::SEE;
                else if (score == 0)
                    flag = ScoreType::SEE_NEUTRAL;
                else
                    flag = ScoreType::SEE_BAD;
                scores_work[i] = make_score(score, flag);
            }
        }
        state = MovePickerState::GOOD_CAPTURES;
        [[fallthrough]];
    }
    case (MovePicker::MovePickerState::GOOD_CAPTURES): {
        if (current_index_ < num_captures) {
            PickedMove picked = select_best<destructive>(current_index_++, num_captures);
            if (get_movetype(picked.score) == ScoreType::SEE_BAD) {
                see_bad_start = current_index_ - 1; // index of first see_bad.
                if constexpr (destructive) {
                    // if we are in destructive search, need to explicitly write it back to array.
                    moves_work[see_bad_start] = picked.move;
                    scores_work[see_bad_start] = picked.score;
                }
                if (gen_all)
                    state = MovePickerState::KILLERS;
                else {
                    current_index_ = see_bad_start;
                    state = MovePickerState::BAD_CAPTURES;
                    goto bad_captures;
                }
            } else {
                return std::make_optional<next_val>(moves_done_++, picked);
            }
        } else {
            if (gen_all) {
                state = MovePickerState::KILLERS;
            } else {
                state = MovePickerState::DONE;
                return std::nullopt;
            }
        }

        [[fallthrough]];
    }
    case (MovePicker::MovePickerState::KILLERS): {
        while (killer_idx < KillerMoves::NUM_KILLERS) {
            Move candidate = killers.at(killer_idx++);
            if (tt_move && *tt_move == candidate)
                continue;
            if (candidate.is_valid() && board.is_move_quiet(candidate) && board.is_move_pseudolegal<is_white>(candidate) &&
                board.is_move_legal_assume_pseudolegal<is_white>(candidate)) {
                return std::make_optional<next_val>(moves_done_++, PickedMove{candidate, make_score(0, ScoreType::KILLER)});
            }
        }

        state = MovePickerState::GEN_QUIETS;
        [[fallthrough]];
    }
    case (MovePicker::MovePickerState::GEN_QUIETS): {
        if (!generated_quiets) {
            generated_quiets = true;
            int num_quiets = board.get_moves<quiet_search, is_white>(std::span(moves_work).subspan(num_captures), in_check);
            quiet_start = num_captures;

            for (int i = quiet_start; i < quiet_start + num_quiets; i++) {
                Move move = moves_work[i];
                if (killers.in_killers(move) || (tt_move && *tt_move == move)) {
                    moves_work[i] = moves_work[quiet_start + num_quiets - 1];
                    num_quiets--;
                    i--; // since it will be increment again -> we go to the same index
                    continue;
                }
                int16_t score = history.get<is_white>(board.get_piece_at(move.source).get_type(), move.target);
                scores_work[i] = make_score(score, ScoreType::QUIET_SAFE);
            }
            quiet_stop = quiet_start + num_quiets;
        }
        state = MovePickerState::GOOD_QUIETS;
        current_index_ = quiet_start;
        [[fallthrough]];
    }
    case (MovePicker::MovePickerState::GOOD_QUIETS): {
        if (current_index_ < quiet_stop) {
            PickedMove picked = select_best<destructive>(current_index_++, quiet_stop);
            return std::make_optional<next_val>(moves_done_++, picked);
        } else {
            state = MovePickerState::BAD_CAPTURES;
            current_index_ = see_bad_start;
        }
        [[fallthrough]];
    }
    case (MovePicker::MovePickerState::BAD_CAPTURES): {
    bad_captures:
        if (current_index_ < num_captures) {
            PickedMove picked = select_best<destructive>(current_index_++, num_captures);
            return std::make_optional<next_val>(moves_done_++, picked);
        } else if (gen_all) {
            state = MovePickerState::BAD_QUIETS;
        } else {
            state = MovePickerState::DONE;
            return std::nullopt;
        }
        [[fallthrough]];
    }
    case (MovePicker::MovePickerState::BAD_QUIETS): {
        // currently dont have this.
        state = MovePickerState::DONE;
        [[fallthrough]];
    }
    case (MovePicker::MovePickerState::DONE): {
        return std::nullopt;
    }
    default:
        __builtin_unreachable();
    }
}
template <bool is_white> template <bool destructive> PickedMove MovePicker<is_white>::select_best(int start, int stop) {
    auto first = scores_work.begin() + start;
    auto it = std::max_element(first, scores_work.begin() + stop);
    int best = static_cast<int>(it - scores_work.begin());

    if constexpr (destructive) {
        MoveScore best_score = *it;

        if (best != start) {
            std::swap(moves_work[best], moves_work[start]);
            scores_work[best] = scores_work[start];
        }
        return {moves_work[start], best_score};
    } else {
        if (best != start) {
            std::swap(moves_work[best], moves_work[start]);
            std::swap(scores_work[start], scores_work[best]);
        }
        return {moves_work[start], scores_work[start]};
    }
}

template <bool is_white> void MovePicker<is_white>::reset_head() {
    current_index_ = 0;
    moves_done_ = 0;
    killer_idx = 0;
    state = MovePicker::MovePickerState::TT_MOVE;
}

template <bool is_white> int MovePicker<is_white>::processed_count() const { return moves_done_; }

template <bool is_white> void MovePicker<is_white>::sort() {
    partial_move_sort<false>(moves_work, scores_work, moves_done_, sorted_count_);
    sorted_count_ = moves_done_;
}
// quiet stop is total moves generated.
// up to an error of the TT-move and the killer moves.
template <bool is_white> MovePicker<is_white>::~MovePicker() { num_moves_generated += (num_captures) + (quiet_stop - quiet_start); }
template class MovePicker<true>;
template class MovePicker<false>;
template PickedMove MovePicker<true>::select_best<true>(int, int);
template PickedMove MovePicker<true>::select_best<false>(int, int);
template PickedMove MovePicker<false>::select_best<true>(int, int);
template PickedMove MovePicker<false>::select_best<false>(int, int);
template std::optional<next_val> MovePicker<true>::next<true>(bool);
template std::optional<next_val> MovePicker<false>::next<true>(bool);
template std::optional<next_val> MovePicker<true>::next<false>(bool);
template std::optional<next_val> MovePicker<false>::next<false>(bool);
template std::pair<int16_t, bool> see_bb<true>(Move, Board &);
template std::pair<int16_t, bool> see_bb<false>(Move, Board &);
template void move_heuristics<true>(std::array<Move, max_legal_moves> &moves, std::array<MoveScore, max_legal_moves> &scores, size_t num_moves, Board &board,
                                    std::optional<Move> tt_move, const History &history, const KillerMoves);
template void move_heuristics<false>(std::array<Move, max_legal_moves> &moves, std::array<MoveScore, max_legal_moves> &scores, size_t num_moves, Board &board,
                                     std::optional<Move> tt_move, const History &history, const KillerMoves);
} // namespace MoveOrder