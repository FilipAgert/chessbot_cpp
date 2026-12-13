#include "search/searcher.h"
#include "core/integer_representation.h"
#include "countermove_history.h"
#include "eval/eval.h"
#include "killers.h"
#include "move.h"
#include "moveorder.h"
#include "search/TT.h"
#include "search/time_manager.h"
#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <vector>
// non member functions
constexpr int MATE_BOUND = Eval::MATE_SCORE - 256; // anything beyond this is a mate score
static constexpr std::array<int, 7> piecevals = {0, 0, 900, 500, 300, 300, 100};

template <bool is_white> bool delta_futility_pruning(int standing_pat, int alpha, int threshhold, const Board &board) {
    Piece_t most_valuable_piece = board.get_piece_bb<!is_white>(pieces::queen) > 0
                                      ? pieces::queen
                                      : (board.get_piece_bb<!is_white>(pieces::rook) > 0                                                       ? pieces::rook
                                         : (board.get_piece_bb<!is_white>(pieces::bishop) | board.get_piece_bb<!is_white>(pieces::knight)) > 0 ? pieces::bishop
                                                                                                                                               : pieces::pawn);
    int big_delta = piecevals[most_valuable_piece] + threshhold;
    if (board.has_pawn_promotion<is_white>()) {
        big_delta += piecevals[pieces::queen] - piecevals[pieces::pawn];
    }
    return standing_pat + big_delta < alpha;
}
inline int score_to_tt(int score, int ply) {
    if (score > MATE_BOUND)
        return std::min(Eval::MATE_SCORE, score + ply);
    if (score < -MATE_BOUND)
        return std::max(-Eval::MATE_SCORE, score - ply);
    return score;
}
inline int score_from_tt(int score, int ply) {
    if (score > MATE_BOUND)
        return score - ply;
    if (score < -MATE_BOUND)
        return score + ply;
    return score;
}
void Searcher::new_game() {
    reset_killers();
    move_history.reset_history();
    countermove_history.clear();
}

SearchResult Searcher::search(const Board &root, const StateStack &state_stack_, const Limits &limits) {
    // reset
    board = root;               // copy
    state_stack = state_stack_; // copy
    while (!restore_info_stack.empty())
        restore_info_stack.pop();
    while (!move_stack.empty())
        move_stack.pop();

    reset_killers();              // TODO: Shift up by two.
    move_history.reset_history(); // maybe dont need to clear unless newgame.
    countermove_history.clear();  // maybe dont need to clear.

    stats = SearchStatistics{};
    in_null = false;
    root_best = Move();
    must_finish_search = false;

    // search
    bool is_white = board.get_turn_color() == pieces::white;
    SearchResult result = is_white ? think_loop<true>(limits) : think_loop<false>(limits);

    // check if we should ponder
    std::vector<Move> pv = result.bestmove ? tt.get_pv(board, *result.bestmove, 2, state_stack) : std::vector<Move>{};

    if (pv.size() > 1 && result.bestmove.has_value()) {
        Move ponder_move = pv.at(1);
        Move bm = result.bestmove.value();
        if (board.is_move_legal_expensive(bm)) {

            RestoreMoveInfo info = board.get_turn_color() == pieces::white ? board.do_move<true>(bm) : board.do_move<false>(bm);
            bool is_valid = board.is_move_legal_expensive(ponder_move);
            board.undo_move(info, bm);
            if (is_valid)
                result.pondermove = std::make_optional(ponder_move);
        }
    }
    return result;
}
// member methods
Searcher::Searcher(Eval::Eval &eval, TranspositionTable &tt, TimeManager &time_manager, const std::atomic<bool> &stop, std::function<void(InfoMsg &&)> on_info,
                   SearchSettings settings)
    : stop_requested(stop), on_info(std::move(on_info)), eval(eval), tt(tt), time_manager(time_manager), settings(settings) {
    precompute_reduction();
}

void Searcher::set_settings(SearchSettings &&settings_) {
    bool recompute = settings.reduction_mult != settings_.reduction_mult || settings.reduction_offset != settings.reduction_offset;
    settings = settings_;
    if (recompute)
        precompute_reduction();
}

template <bool is_white> SearchResult Searcher::think_loop(const Limits &limits) {
    SearchResult res;
    bool king_checked = board.king_checked<is_white>();
    int num_moves = board.get_moves<full_search, is_white>(move_arr[0], king_checked);
    if (num_moves > 0)
        res.bestmove = std::make_optional(move_arr[0][0]);
    else {
        if (num_moves == 0) {
            InfoMsg new_msg;
            new_msg.stringmsg = true;
            if (king_checked) {
                std::string othercol = is_white ? "black" : "white";
                new_msg.string = "mate detected " + othercol + " has won the game.";
            } else {
                new_msg.string = "draw detected";
            }
            on_info(std::move(new_msg));
            return res;
        }
    }

    int max_depth = limits.depth.has_value() ? limits.depth.value() + 1 : MAX_PLY;
    nodes_cap = limits.nodes.has_value() ? limits.nodes.value() : std::numeric_limits<long>::max();
    int preveval = 0;

    for (int depth = 1; ((depth < max_depth) && time_manager.get_should_start_new_iteration(depth)); depth++) {
        stats.seldepth = 0;
        root_best = Move();

        must_finish_search = (depth == 1);
        auto [eval, nt] = aspiration_search<is_white>(preveval, depth);
        must_finish_search = false;
        if (std::abs(eval) > MATE_BOUND) {
            // start matesearch at dmate = depth - 2
            int mate_ply = Eval::MATE_SCORE - std::abs(eval);
            int alpha = eval;
            int beta = Eval::MATE_SCORE;
            Move prev_best = root_best;
            if (eval > 0) { // Only do a mate search at shallow depths... need to
                            // benchmark but without prunings its slower
                int max_dmate = mate_ply - 2;
                if (max_dmate > 0) {
                    time_manager.set_matesearch_on(false);
                    for (int d = 1; d <= max_dmate; d += 2) {
                        if (!time_manager.get_should_start_new_iteration(d)) {
                            time_manager.set_matesearch_off();
                            break;
                        }
                        auto [eval_ms, nt_ms] = alpha_beta<true, is_white, false, true, NodeType::PV>(d, 0, alpha, beta, 0);
                        if (eval_ms > eval && root_best.is_valid() && nt_ms != SearchNodeType::timeout) {
                            eval = eval_ms;
                            alpha = eval;
                            time_manager.set_matesearch_off();
                            break;
                        } else
                            root_best = prev_best;
                    }
                }
            } else {
                // losing mate: search at depth without pruning to try to find an escape
                // or delay.
                int dmate = std::max(mate_ply, depth);
                time_manager.set_matesearch_on(true);
                auto [eval_ms, nt_ms] = alpha_beta<true, is_white, false, true, NodeType::PV>(dmate, 0, alpha, beta, 0);
                if (eval_ms > eval && nt_ms != SearchNodeType::timeout)
                    eval = eval_ms;
                else
                    root_best = prev_best;
                time_manager.set_matesearch_off();
            }
        }
        if (nt == SearchNodeType::timeout) {
            if (root_best.is_valid() && board.is_move_legal_expensive(root_best)) {
                if (!res.bestmove || *res.bestmove != root_best) {
                    InfoMsg new_msg;
                    new_msg.nodes = stats.nodes_evaluated + stats.nodes_quiesence_evaluated;
                    new_msg.time = time_manager.get_time_elapsed();
                    new_msg.depth = depth;
                    new_msg.pv = tt.get_pv(board, root_best, depth, state_stack);
                    new_msg.seldepth = stats.seldepth;
                    new_msg.hashfill = tt.load_factor();
                    new_msg.score = eval;
                    new_msg.reduction_average = (float(stats.reductions_total) / float(stats.reductions_cnt));
                    new_msg.reduction_research = (float(stats.research_cnt) / float(stats.reductions_cnt));
                    new_msg.reduction_times = stats.reductions_cnt;
                    on_info(std::move(new_msg));
                }
                res.bestmove = std::make_optional(root_best);
                res.depth = depth;
                res.score = eval;
            }
            break;
        }

        if (root_best.is_valid() && board.is_move_legal_expensive(root_best)) {
            res.bestmove = std::make_optional(root_best);
            res.depth = depth;
            res.score = eval;
        }
        // std::pair<int, uint8_t> result = alpha_beta<true, is_white>(depth, 0,
        // alpha, beta, 0);
        InfoMsg new_msg;
        new_msg.nodes = total_nodes();
        new_msg.time = time_manager.get_time_elapsed();
        new_msg.depth = depth;
        new_msg.pv = res.bestmove ? tt.get_pv(board, *res.bestmove, depth, state_stack) : std::vector<Move>{};
        new_msg.seldepth = stats.seldepth;
        new_msg.hashfill = tt.load_factor();
        new_msg.score = eval;
        new_msg.reduction_average = (float(stats.reductions_total) / float(stats.reductions_cnt));
        new_msg.reduction_research = (float(stats.research_cnt) / float(stats.reductions_cnt));
        new_msg.reduction_times = stats.reductions_cnt;
        on_info(std::move(new_msg));

        preveval = eval;
        std::optional<int> moves_to_mate = Eval::moves_to_mate(eval);
        if (moves_to_mate) {
            break;
        }
        // Don't bother searching more if we only have 1 legal move & if we did not
        // specify a depth.
        if (num_moves == 1 && (!limits.depth) && (!limits.nodes)) {
            break;
        }
    }
    // to not send bestmove early if we go to max depth or find mate while in
    // ponder.
    while (time_manager.is_pondering() && !should_abort()) {
        std::this_thread::sleep_for(1ms);
    }
    return res;
}

template <bool is_white> std::pair<int, SearchNodeType> Searcher::aspiration_search(int preveval, int depth) {
    int delta = settings.initial_aspiration_window;
    int alpha = -INF;
    int beta = INF;
    if (depth > 1 && settings.enable_aspiration) {
        alpha = std::max(-INF, preveval - delta);
        beta = std::min(INF, preveval + delta);
    }
    int fails = 0;
    while (true) {
        auto res = alpha_beta<true, is_white, false, false, NodeType::PV>(depth, 0, alpha, beta, 0);
        if (res.second == SearchNodeType::timeout)
            return res;
        int score = res.first;
        if (score > alpha && score < beta)
            return res;
        if (score <= alpha)
            alpha = (++fails > 2) ? -INF : std::max(-INF, score - delta);
        else
            beta = (++fails > 2) ? INF : std::min(INF, score + delta);
        delta *= 4;
    }
    return {0, SearchNodeType::timeout};
}

template <bool is_root, bool is_white, bool is_zw, bool is_mate_search, NodeType node_type>
std::pair<int, SearchNodeType> Searcher::alpha_beta(int depth, int ply, int alpha, int beta, int num_extensions) {
    if (should_abort()) {
        return {0, SearchNodeType::timeout};
    }
    stats.nodes_evaluated++;
    stats.seldepth = std::max(ply, stats.seldepth);
    if (is_draw(ply, false)) {
        return {0, SearchNodeType::exact}; // Checks if position is a repeat.
    }
    if (depth <= 0) {
        if constexpr (!is_mate_search) {
            stats.nodes_evaluated--;
            return quiesence<is_white, false>(ply, alpha, beta);
        } else {
            if (alpha >= MATE_BOUND || beta < -MATE_BOUND) {
                // winning mate search
                if (board.king_checked<is_white>()) {
                    int num_moves = board.get_moves<full_search, is_white>(move_arr[ply], true);
                    stats.moves_generated += num_moves;
                    if (num_moves == 0) {
                        return {-Eval::MATE_SCORE + ply, SearchNodeType::exact};
                    }
                }
                return {eval.evaluate(board), SearchNodeType::exact};
            }
            stats.nodes_evaluated--;
            return quiesence<is_white, true>(ply, alpha, beta);
            // losing mate search enteres quiesence!
        }
    }

    if (ply >= MAX_PLY - 1) {
        return {eval.evaluate(board), SearchNodeType::exact};
    };

    Move best_curr_move;
    int bestscore = -INF;
    SearchNodeType nodetype = SearchNodeType::ub;

    uint64_t zob_hash = state_stack.top().hash;
    TTProbeResult tt_probe = probe_tt < !is_root && !is_mate_search && node_type != NodeType::PV > (zob_hash, depth, ply, alpha, beta);
    if (tt_probe.cutoff)
        return {tt_probe.score, tt_probe.bound};
    std::optional<Move> first_move = tt_probe.tt_move;

    bool king_checked = board.king_checked<is_white>();
    bool may_zugzwang = Eval::can_zugzwang<is_white>(board);
    int standing_pat = eval.evaluate(board);
    // reverse futilty pruning
    // conditions: not PV
    //             not in check
    //             tt move is not capture and exists.
    if constexpr (node_type != NodeType::PV) {
        if (first_move && !king_checked && !board.is_move_capture(first_move.value())) {
            int rfp;
            const int rfp_lim = beta + settings.rfp_depth_scale * depth;
            if (tt_probe.bound == SearchNodeType::exact || tt_probe.bound == SearchNodeType::ub) {
                standing_pat = tt_probe.score;
                rfp = standing_pat;
            } else if (tt_probe.bound == SearchNodeType::lb && tt_probe.score > rfp_lim) {
                rfp = tt_probe.score;
            } else {
                rfp = standing_pat;
            }
            if (rfp > rfp_lim) {
                return {beta, SearchNodeType::lb};
            }
        }
    }

    // null move pruning
    // If we don't make a move, and the store is still beating beta, we are sure
    // this branch is not worth searching (Since our score is way too high) Even
    // doing nothing (worst possible move) is good.
    if constexpr (node_type != NodeType::CUT && !is_mate_search) {
        const int reduction = settings.nullmove_r;
        if (!(king_checked | may_zugzwang) && (depth > reduction + 1) && !in_null) {
            in_null = true;
            make_nullmove<is_white>();
            std::pair<int, SearchNodeType> res =
                alpha_beta<false, !is_white, true, is_mate_search, NodeType::CUT>(depth - reduction - 1, ply + 1, -beta, -(beta - 1), num_extensions);
            int eval = -res.first;
            undo_move<is_white>();
            in_null = false;
            if (res.second == SearchNodeType::timeout)
                return res;
            if (eval >= beta) { // even doing nothing is good: prune
                return {beta, SearchNodeType::lb};
            }
        }
    }
    // Handle if king is checked or no moves can be made.
    Move prevmove = !is_root ? move_stack.top() : Move();
    MoveOrder::MovePicker<is_white> picker(MoveOrder::MoveGenContext(move_arr[ply], move_heuristic_score[ply], board, first_move, killer_moves[ply],
                                                                     countermove_history, prevmove, move_history, king_checked),
                                           stats.moves_generated);

    // Multicut pruning.
    // Applies in cut nodes with zero width.
    // Should benchmark later, apparently may be negative impact in some cases.
    // Here, it was 17 +/- 13 elo.
    if constexpr (is_zw && node_type == NodeType::CUT && !is_mate_search) {
        // how do we check how many moves are available here without generating them??...

        if (depth >= settings.mc_r) {
            int c = 0;
            int i = 0;
            while (i < settings.mc_m && (settings.mc_m - i) >= (settings.mc_c - c)) {
                auto picked = picker.template next<false>();
                if (!picked)
                    break;
                i++;
                MoveOrder::PickedMove moveres = picked->second;

                make_move<is_white>(moveres.move);
                std::pair<int, SearchNodeType> res =
                    alpha_beta<false, !is_white, is_zw, is_mate_search, NodeType::ALL>(depth - 1 - settings.mc_r, ply + 1, -beta, -(beta - 1), num_extensions);
                undo_move<is_white>();
                if (res.second == SearchNodeType::timeout)
                    return res;

                if (-res.first >= beta) {
                    if (++c >= settings.mc_c) {
                        return {beta, SearchNodeType::lb};
                    }
                }
            }
            picker.reset_head(); // redo search for real.
        }
    }

    // Normal move generation.
    //
    while (auto picked = picker.template next<true>()) {
        const auto [i, moveres] = *picked;
        bool move_quiet = board.is_move_quiet(moveres.move);
        make_move<is_white>(moveres.move);
        bool enemy_king_checked = board.king_checked<!is_white>();

        int extension = 0;
        if constexpr (!is_mate_search) {
            extension = calculate_extension(moveres.move, i, num_extensions, enemy_king_checked);
        } else if (alpha < MATE_BOUND && beta >= -MATE_BOUND) {
            // this branch if we are in a losing mate search.
            // a winning mate search gets no extensions.
            extension = calculate_extension(moveres.move, i, num_extensions, enemy_king_checked);
        }
        int eval;
        std::pair<int, SearchNodeType> res;
        if (i == 0) {
            constexpr NodeType child_node = node_type == NodeType::PV ? NodeType::PV : (node_type == NodeType::CUT ? NodeType::ALL : NodeType::CUT);
            res = alpha_beta<false, !is_white, is_zw, is_mate_search, child_node>(depth - 1 + extension, ply + 1, -beta, -alpha, num_extensions + extension);
        } else {
            // futility pruning:
            //  if move is quiet, and standing pat + margin*depth < alpha,
            //  if move does not check, it will likely not raise alpha.
            if constexpr (node_type != NodeType::PV) {
                uint8_t mt = MoveOrder::get_movetype(moveres.score);
                int margin = settings.futility_pruning_margin;
                if (depth <= 4 && !king_checked && !enemy_king_checked && (standing_pat + margin * depth <= alpha) &&
                    ((mt & (MoveOrder::ScoreType::QUIET_SAFE | MoveOrder::ScoreType::QUIET_UNSAFE)) > 0)) {
                    undo_move<is_white>();
                    continue;
                }
            }

            constexpr NodeType child_node = node_type == NodeType::CUT ? NodeType::ALL : NodeType::CUT;
            // PVS: Run null window search.
            int r = 0;
            // late move reduction:
            if constexpr (!is_root && !is_mate_search) {
                if (depth >= 3 && i >= 3 && move_quiet && (!king_checked) && (!enemy_king_checked) && extension == 0 &&
                    (MoveOrder::get_movetype(moveres.score) != MoveOrder::ScoreType::KILLER)) {
                    r = reductions[std::min(depth, REDUCTION_DEPTH_CAP - 1)][i];
                    r = std::min(depth + extension - 2,
                                 r); // clamp to assure we do not go into quiesence.
                    stats.reductions_total += r;
                    stats.reductions_cnt++;
                }
            }
            res = alpha_beta<false, !is_white, true, is_mate_search, child_node>(depth - 1 + extension - r, ply + 1, -(alpha + 1), -alpha,
                                                                                 num_extensions + extension);
            if (res.second == SearchNodeType::timeout) {
                undo_move<is_white>();
                return res;
            }
            eval = -res.first;
            // full search, null window
            if (eval > alpha && r > 0) {
                res = alpha_beta<false, !is_white, true, is_mate_search, child_node>(depth - 1 + extension, ply + 1, -(alpha + 1), -alpha,
                                                                                     num_extensions + extension);
                if (res.second == SearchNodeType::timeout) {
                    undo_move<is_white>();
                    return res;
                }
                eval = -res.first;
                stats.research_cnt++;
            }

            // pvs kicks in: Full window. //should be nodetype PV here?
            if ((eval > alpha) && (eval < beta)) {
                res = alpha_beta<false, !is_white, is_zw, is_mate_search, NodeType::PV>(depth - 1 + extension, ply + 1, -beta, -alpha,
                                                                                        num_extensions + extension);
                if (res.second == SearchNodeType::timeout) {
                    undo_move<is_white>();
                    return res;
                }
            }
        }
        eval = -res.first;
        undo_move<is_white>();
        if (res.second == SearchNodeType::timeout)
            return res;
        if (eval > bestscore) {
            bestscore = eval;
            best_curr_move = moveres.move;
        }
        if constexpr (is_root) {
            if (eval > alpha)
                root_best = moveres.move;
        }
        if (eval >= beta) { // FAIL HIGH.
            tt.store(zob_hash, best_curr_move, score_to_tt(beta, ply), SearchNodeType::lb,
                     depth); // Can update hash to curr depth.

            if (move_quiet) {
                killer_moves[ply].insert(moveres.move);
                int bonus = depth * depth;
                Piece_t moved_piece = board.get_piece_at(moveres.move.source).get_type();
                if constexpr (!is_root)
                    move_history.update<is_white>(moved_piece, moveres.move.target, bonus);

                countermove_history.update(prevmove, moved_piece, moveres.move.target, bonus);
                for (int j = picker.index_of_latest_move() - 1; j >= picker.quiet_first(); j--) {
                    if (move_quiet) {
                        // penalize old moves.
                        Piece_t moved_piece = board.get_piece_at(move_arr[ply][j].source).get_type();
                        move_history.update<is_white>(moved_piece, move_arr[ply][j].target, -bonus);
                        if constexpr (!is_root) {
                            countermove_history.update(prevmove, moved_piece, move_arr[ply][j].target, -bonus);
                        }
                    }
                }
            }
            return {beta, SearchNodeType::lb}; // This move is too good. The
                                               // minimising player (beta) will never

            // allow the board to go here. we can return.
        }
        if (eval > alpha) { // if alpha is raised, then we have found an exact node.
            alpha = eval;   // if alpha is never raised, the value returned will be an
                            // upper bound.
            nodetype = SearchNodeType::exact;
        }
    }

    if (picker.processed_count() == 0) {
        if (king_checked) {
            return {-Eval::MATE_SCORE + ply, SearchNodeType::exact};
        } else {
            return {0, SearchNodeType::exact};
        }
    }
    tt.store(zob_hash, nodetype == SearchNodeType::exact ? best_curr_move : Move(), score_to_tt(alpha, ply), nodetype, depth);
    return {alpha, nodetype};
}

template <bool is_white, bool is_mate_search> std::pair<int, SearchNodeType> Searcher::quiesence(int ply, int alpha, int beta) {
    if (should_abort()) {
        return {0, SearchNodeType::timeout};
    }
    stats.nodes_quiesence_evaluated++;
    if (is_draw(ply, true))
        return {0, SearchNodeType::exact};
    if (ply >= MAX_PLY - 1) {
        return {eval.evaluate(board), SearchNodeType::exact};
    }

    uint64_t zob_hash = state_stack.top().hash;
    TTProbeResult probe = probe_tt<!is_mate_search>(zob_hash, 0, ply, alpha, beta);
    if (probe.cutoff)
        return {probe.score, probe.bound};
    std::optional<Move> tt_move = probe.tt_move;

    const bool in_check = board.king_checked<is_white>();
    const bool may_zugwang = Eval::can_zugzwang<is_white>(board);
    int standing_pat = eval.evaluate(board);
    if (!in_check) {
        if (!may_zugwang && standing_pat >= beta) {
            return {beta, SearchNodeType::lb};
        }

        // delta futility pruning
        // prune branch if we cannot improve score even with best capture and
        // promotion.
        if (delta_futility_pruning<is_white>(standing_pat, alpha, settings.delta_futility_threshold, board)) {
            return {alpha, SearchNodeType::ub};
        }
        alpha = std::max(alpha, standing_pat);
    }
    bool gen_all = in_check;
    MoveOrder::MovePicker<is_white> picker(MoveOrder::MoveGenContext(move_arr[ply], move_heuristic_score[ply], board, tt_move, killer_moves[ply],
                                                                     countermove_history, move_stack.top(), move_history, in_check),
                                           stats.moves_generated);

    while (auto picked = picker.template next<true>(gen_all)) {
        const auto [i, moveres] = *picked;
        uint8_t mt = MoveOrder::get_movetype(moveres.score);
        if (!in_check && mt <= MoveOrder::ScoreType::SEE_BAD)
            break; // do not consider bad captures.
#ifndef NDEBUG
        if (!(in_check ||
              (board.get_piece_at(moveres.move.target).value || moveres.move.flag == moveflag::MOVEFLAG_pawn_ep_capture || moveres.move.is_promotion()))) {
            picked = picker.template next<true>(gen_all);
        }
#endif
        // delta pruning:
        //  check if delta threshhold is reached
        if ((!in_check) && !(may_zugwang)) {
            int extra = piecevals[board.get_piece_at(moveres.move.target).get_type()];
            extra += piecevals[moveres.move.get_promotion()]; // doesn't detract pawn
                                                              // value if promotion...
            extra += moveres.move.flag == moveflag::MOVEFLAG_pawn_ep_capture ? piecevals[pieces::pawn] : 0;
            assert(extra > 0);

            // worth checking branch!
            if (!(standing_pat + extra + settings.delta_futility_threshold > alpha))
                continue;
        }
        // end delta pruning

        make_move<is_white>(moveres.move);
        std::pair<int, SearchNodeType> res = quiesence<!is_white, is_mate_search>(ply + 1, -beta, -alpha);
        int eval = -res.first;
        undo_move<is_white>();
        if (res.second == SearchNodeType::timeout)
            return {0, SearchNodeType::timeout};
        if (eval >= beta) {
            if (board.is_move_quiet(moveres.move))
                killer_moves[ply].insert(moveres.move);

            return {beta, SearchNodeType::lb};
        }
        alpha = std::max(eval, alpha);
    }
    if (picker.processed_count() == 0 && in_check)
        return {-Eval::MATE_SCORE + ply, SearchNodeType::exact};

    return {alpha, SearchNodeType::ub};
}
template <bool is_white> void Searcher::make_nullmove() {
    Move nullmove = Move(0, 0, moveflag::MOVEFLAG_null_move);
    RestoreMoveInfo info = board.do_move<is_white, moveflag::MOVEFLAG_null_move>(nullmove);
    uint64_t hash = state_stack.top().hash ^ hasher.delta(info.delta);
    tt.prefetch(hash);
    eval.push_move(info.delta, nullmove, board);
    move_stack.push(nullmove);
    restore_info_stack.push(info);
    state_stack.push({hash, board.get_num_pieces()}); // same number of pieces due to nullmove
    assert(state_stack.top() == hasher.hash_board(board));
}
template <bool is_white> void Searcher::make_move(Move move) {
    RestoreMoveInfo info = board.do_move<is_white>(move);
    uint64_t hash = state_stack.top().hash ^ hasher.delta(info.delta);
    tt.prefetch(hash);
    eval.push_move(info.delta, move, board);
    move_stack.push(move);
    restore_info_stack.push(info);
    state_stack.push({hash, board.get_num_pieces()});
    assert(state_stack.top().hash == hasher.hash_board(board));
}

template <bool is_white> void Searcher::undo_move() {
    Move move = move_stack.top();
    RestoreMoveInfo info = restore_info_stack.top();
    eval.pop_move(move, board);
    move_stack.pop();
    restore_info_stack.pop();
    board.undo_move<is_white>(info, move);
    state_stack.pop();
}
long Searcher::total_nodes() const { return stats.nodes_evaluated + stats.nodes_quiesence_evaluated; }
bool Searcher::should_abort() const { return (total_nodes() >= nodes_cap) || stop_requested || (!must_finish_search && time_manager.get_should_stop()); }

int Searcher::reduction(int depth, int i) const {
    int r = std::floor(settings.reduction_offset + std::log(double(depth)) * std::log(double(i)) * settings.reduction_mult);
    return std::min(r, depth - 2);
}

void Searcher::precompute_reduction() {
    for (size_t depth = 1; depth < REDUCTION_DEPTH_CAP; depth++) {
        for (size_t i = 1; i < max_legal_moves; i++) {
            reductions[depth][i] = reduction(depth, i);
        }
    }
}
bool Searcher::is_repetition(int ply) {
    // Checks if we have repeated this board state.
    return state_stack.is_repetition(state_stack.len() - ply - 1);
}
bool Searcher::is_draw(int ply, bool quiesence) {
    if (quiesence)
        return Eval::insufficient_mating_material(board);
    else
        return Eval::insufficient_mating_material(board) || is_repetition(ply) || Eval::forced_draw_ply(board);
}

int Searcher::calculate_extension(const Move move, uint8_t movenum, int num_extensions, bool enemy_king_checked) const {
    constexpr int max_num_extensions = 16;

    int extension = 0;
    if (num_extensions < max_num_extensions) {
        if (enemy_king_checked)
            extension = 1;
    }
    // if (movenum > 3)
    //     extension -= 1;
    return extension;
}

void Searcher::reset_killers() {
    static constexpr KillerMoves empty = {std::pair<Move, Move>(Move(), Move())};
    killer_moves.fill(empty);
}

void Searcher::ponderhit() { time_manager.ponderhit(); }

template <bool can_cutoff> TTProbeResult Searcher::probe_tt(uint64_t hash, int depth, int ply, int &alpha, int &beta) {
    TTProbeResult res;
    std::optional<TranspositionEntry> maybe_entry = tt.get(hash);
    if (maybe_entry) {
        const TranspositionEntry &entry = maybe_entry.value();
        if (entry.is_valid_move())
            res.tt_move = entry.bestmove;
        res.score = entry.eval;
        res.bound = entry.nodetype;

        if constexpr (can_cutoff) {
            if (tt.is_useable_entry(entry, depth)) {
                // If exact, return score
                int eval = score_from_tt(entry.eval, ply);
                bool is_mate = std::abs(eval) > MATE_BOUND;
                if (!is_mate || entry.age == tt.age) {
                    if (entry.is_exact()) { // if exact value
                        res.cutoff = true;
                        res.score = eval;
                    } else if (entry.is_lb()) {
                        if (eval >= beta) { // if its a lower bound, but this lower bound is
                                            // BETTER than
                            // any move opponent can make
                            // a lower bound can tighten alpha
                            res.score = beta;
                            res.cutoff = true;
                        }
                        alpha = std::max(alpha, eval);
                    } else if (entry.is_ub()) {
                        if (eval < alpha) { // if its an upper bound, and this upper bound is worse
                                            //
                            res.cutoff = true;
                            res.score = alpha;
                            // than any move we could make, dont need to search more.
                        }
                        beta = std::min(beta, eval);
                    }
                }
            }
        }
    }
    return res;
}
