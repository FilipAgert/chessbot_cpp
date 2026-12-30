#include "search/searcher.h"
#include "countermove_history.h"
#include "eval/eval.h"
#include "killers.h"
#include "eval/interior_node_detection.h"
#include "move.h"
#include "moveorder.h"
#include "piece.h"
#include "search/TT.h"
#include "search/time_manager.h"
#include "tables/egtb.h"
#include <algorithm>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>
// non member functions
constexpr int MATE_BOUND = Eval::MATE_SCORE - 256; // anything beyond this is a mate score
static constexpr std::array<int, 7> piecevals = {0, 0, 900, 500, 300, 300, 100};

template <bool is_white> bool delta_futility_pruning(int standing_pat, int alpha, int threshhold, const Board &board) {
    PieceType most_valuable_piece =
        board.get_piece_bb<!is_white>(PieceType::QUEEN) > 0
            ? PieceType::QUEEN
            : (board.get_piece_bb<!is_white>(PieceType::ROOK) > 0                                                          ? PieceType::ROOK
               : (board.get_piece_bb<!is_white>(PieceType::BISHOP) | board.get_piece_bb<!is_white>(PieceType::KNIGHT)) > 0 ? PieceType::BISHOP
                                                                                                                           : PieceType::PAWN);
    int big_delta = piecevals[most_valuable_piece.v] + threshhold;
    if (board.has_pawn_promotion<is_white>()) {
        big_delta += piecevals[PieceType::QUEEN] - piecevals[PieceType::PAWN];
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

RootPvMoves::RootPvMoves() { reserve(MAX_PLY); }

void PVMoves::push_back(Move move) {
    assert(length < MAX_PLY);
    moves[length++] = move;
}
void PVMoves::update(Move move, const PVMoves *childpv) {
    assert(childpv == nullptr || childpv->length < MAX_PLY);
    size_t child_len = childpv ? childpv->length : 0;
    moves[0] = move;
    if (childpv)
        std::copy_n(childpv->begin(), child_len, moves.begin() + 1);
    length = child_len + 1;
}
bool PVMoves::empty() const { return length == 0; }
Move *PVMoves::begin() { return moves.begin(); }
Move *PVMoves::end() { return moves.begin() + length; }
const Move *PVMoves::begin() const { return moves.begin(); }
const Move *PVMoves::end() const { return moves.begin() + length; }
RootMove::RootMove(Move m) {
    pv.push_back(m);
    previous_pv.push_back(m);
}

// > to sort in descending order.
bool RootMove::operator<(const RootMove &other) const { return score != other.score ? score > other.score : prev_score > other.prev_score; }
bool RootMove::operator==(const Move &other) const { return pv[0] == other; }
void RootMove::update(int s, int e) {
    score = s;
    effort = e;
}
void RootMove::update_pv(int value, int alpha, int beta, const PVMoves &child_pv) {
    score = value;
    pv.resize(1);
    pv.insert(pv.end(), child_pv.begin(), child_pv.end());

    inexact_lower = value >= beta;
    inexact_upper = value <= alpha;
}

void RootMove::shift_to_previous() {
    if (score != -INF) {
        previous_pv = pv;
        prev_inexact_lower = inexact_lower;
        prev_inexact_upper = inexact_upper;
    }
    prev_score = score;
    prev_effort = effort;
    score = -INF;
    effort = 0;
    pv.resize(1);
}
void RootMove::shift_to_exact() {
    if (score == -INF || pv.empty()) {
        pv = previous_pv;
        score = prev_score;

        inexact_lower = prev_inexact_lower;
        inexact_upper = prev_inexact_upper;
    }
    assert(score != -INF || prev_score != -INF);
}

void StackEntry::clear() { pv.length = 0; }
// Searcher start
void Searcher::new_game() {
    reset_killers();
    move_history.reset_history();
    countermove_history.clear();
}

bool Searcher::report_iteration(int depth, bool timed_out) {
    const RootMove &rm = root_moves[0];

    const bool fresh = rm.score != -INF;

    if (!fresh && timed_out)
        return false;
    // previous iteration already reported

    const int score = fresh ? rm.score : rm.prev_score;
    const int info_depth = fresh ? depth : depth - 1;
    const bool lower = fresh ? rm.inexact_lower : rm.prev_inexact_lower;
    const bool upper = fresh ? rm.inexact_upper : rm.prev_inexact_upper;
    const RootPvMoves &pv = fresh ? rm.pv : rm.previous_pv;
    if (pv.empty() || info_depth < 1)
        return false;

    const float red_cnt = float(stats.reductions_cnt);
    InfoMsg msg;
    msg.nodes = stats.nodes_evaluated;
    msg.time = time_manager.get_time_elapsed();
    msg.depth = info_depth;
    msg.seldepth = stats.seldepth;
    msg.pv = std::vector<Move>(pv.begin(), pv.end());
    msg.hashfill = tt.load_factor();
    msg.score = score;
    msg.reduction_average = red_cnt > 0 ? float(stats.reductions_total) / red_cnt : 0.f;
    msg.reduction_research = red_cnt > 0 ? float(stats.research_cnt) / red_cnt : 0.f;
    msg.reduction_times = stats.reductions_cnt;
    msg.lower_bound = lower;
    msg.upper_bound = upper;
    on_info(std::move(msg));
    return true;
}

const RootMove &Searcher::get_rootmove(Move move) const {
    auto it = std::find(root_moves.begin(), root_moves.end(), move);

    if (it == root_moves.end())
        throw std::out_of_range("Move does not exist in rootmoves");

    return *it;
}

const RootMove &Searcher::get_bestmove() const {
    if (root_moves.empty())
        throw std::runtime_error("No bestmove to get.");
    return root_moves.at(0);
}

void Searcher::search(const Board &root, const StateStack &state_stack_, const Limits &limits) {
    // reset
    board = root;               // copy
    state_stack = state_stack_; // copy
    for (StackEntry &entry : stack)
        entry.clear();

    reset_killers();              // TODO: Shift up by two.
    move_history.reset_history(); // maybe dont need to clear unless newgame.
    countermove_history.clear();  // maybe dont need to clear.

    in_null = false;
    must_finish_search = false;

    // search
    bool is_white = board.get_turn_color() == Color::WHITE;
    is_white ? iterative_deepening<true>(limits) : iterative_deepening<false>(limits);
}
// member methods
Searcher::Searcher(Eval::Eval &eval, std::shared_ptr<Tables::EGTable> eg_table, TranspositionTable &tt, TimeManager &time_manager, const std::atomic<bool> &stop, std::function<void(InfoMsg &&)> on_info,
                   SearchSettings settings)
    : stop_requested(stop), on_info(std::move(on_info)), eval(eval),eg_table(eg_table), tt(tt), time_manager(time_manager), settings(settings) {
    precompute_reduction();
    stack.resize(MAX_PLY);
}

void Searcher::set_settings(SearchSettings &&settings_) {
    bool recompute = settings.reduction_mult != settings_.reduction_mult || settings.reduction_offset != settings.reduction_offset;
    settings = settings_;
    if (recompute)
        precompute_reduction();
}

template <bool is_white> void Searcher::iterative_deepening(const Limits &limits) {
    bool king_checked = board.king_checked<is_white>();
    int num_moves = board.get_moves<full_search, is_white>(move_arr[0], king_checked);
    root_moves = RootMoves(move_arr[0].begin(), move_arr[0].begin() + num_moves);
    if (num_moves == 0) {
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
            return;
        }
    }
    // endgame table:
    // As the endgame table only gives if position is winning, losing, or drawn ( but not bestmove) we need to still search
    // all moves. We restrict the search to be in the best possible.
    // If current board state is in a table, and e.g. is winning, we only allow to search for moves that are also winning.
    // Our heuristic eval will find the path to mate. 
    auto keep = root_moves;
    bool eg_table_has_forced_win = eg_table ? eg_table->has_forced_win(board) : false;
    std::optional<Tables::Result> table_res = eg_table ? eg_table->probe_res(board) : std::nullopt;
    std::erase_if(keep, [&](const RootMove& rm) {
        auto info = board.do_move<is_white>(rm.pv[0]);
        std::optional<Tables::Result> move_res = eg_table ? eg_table->probe_res(board) : std::nullopt;
        board.undo_move<is_white>(info, rm.pv[0]);
        Tables::Result winning = is_white ? Tables::Result::WHITE : Tables::Result::BLACK;
        if (move_res){ // move has a table entry
            if (table_res){ 
                if (*move_res != *table_res)
                    return true;
                    // if we are in table, and this move is worse than current board, do not allow to explore it. There must be at least one move which is viable.
            } else if (eg_table_has_forced_win && *move_res != winning)
                return true;
                // a move may enter a eg-table without this board state being one. 
                // Optimally, we disallow any move which is not winning. 
                // If any move is winning, we force to take only winning moves.
                // If drawing or losing, we allow all moves to be explored. 
                // As drawn entries show up in search, we should not stumble into a loss unless our heuristic gives positive eval for a forced loss position,
                // in which case the search will avoid to take the forced draw.
        } else if (!table_res && eg_table_has_forced_win)
            return true;
        // this else if triggers if at least one move is in table and winning, 
        // AND we are currently NOT in a eg-tablebase. 
        // If we are in a tablebase, we must allow unconditionally to leave it.
        // E.g. pawn promote to queen leaving KPK table
        return false;
    });
    if(!keep.empty())
        root_moves = std::move(keep);

    int max_depth = limits.depth.has_value() ? limits.depth.value() + 1 : MAX_PLY;
    nodes_cap = limits.nodes.has_value() ? limits.nodes.value() : std::numeric_limits<long>::max();
    int preveval = 0;

    must_finish_search = true;
    for (int depth = 1; ((depth < max_depth) && time_manager.get_should_start_new_iteration(depth)); depth++) {
        stats = SearchStatistics{};
        bestmove_changes = 0;
        for (RootMove &move : root_moves)
            move.shift_to_previous(); // incase a timeout.

        auto [eval, nt] = aspiration_search<is_white>(preveval, depth);
        must_finish_search = false;
        if (std::abs(eval) > MATE_BOUND)
            eval = mate_search<is_white>(eval, depth);

        std::stable_sort(root_moves.begin(), root_moves.end());

        report_iteration(depth, nt == Bound::Timeout);

        preveval = eval;
        if (Eval::moves_to_mate(eval)) {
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
}

template <bool is_white> int Searcher::mate_search(int score, int depth) {
    if (std::abs(score) <= MATE_BOUND)
        return score;

    const int mate_ply = Eval::MATE_SCORE - std::abs(score);
    const RootMoves previous_root_moves = root_moves;
    int result = score;

    if (score > 0) {
        const int max_dmate = mate_ply - 2;
        if (max_dmate > 0) {
            time_manager.set_matesearch_on(false);
            for (int d = 1; d <= max_dmate; d += 2) {
                if (!time_manager.get_should_start_new_iteration(d))
                    break;

                root_moves = previous_root_moves;
                auto [mate_score, bound] = search<is_white, false, true, NodeType::Root>(d, 0, score, Eval::MATE_SCORE, 0);
                if (mate_score > score && bound != Bound::Timeout) {
                    result = mate_score;
                    std::stable_sort(root_moves.begin(), root_moves.end());
                    break;
                }
                root_moves = previous_root_moves;
            }
            time_manager.set_matesearch_off();
        }
    } else {
        const int dmate = std::max(mate_ply, depth);
        time_manager.set_matesearch_on(true);

        auto [mate_score, bound] = search<is_white, false, true, NodeType::Root>(dmate, 0, score, Eval::MATE_SCORE, 0);
        if (mate_score > score && bound != Bound::Timeout) {
            result = mate_score;
            std::stable_sort(root_moves.begin(), root_moves.end());
        } else {
            root_moves = previous_root_moves;
        }

        time_manager.set_matesearch_off();
    }

    return result;
}

template <bool is_white> std::pair<int, Bound> Searcher::aspiration_search(int preveval, int depth) {
    int delta = settings.initial_aspiration_window;
    int alpha = -INF;
    int beta = INF;
    if (depth > 1 && settings.enable_aspiration) {
        alpha = std::max(-INF, preveval - delta);
        beta = std::min(INF, preveval + delta);
    }
    int fails = 0;
    while (true) {
        auto res = search<is_white, false, false, NodeType::Root>(depth, 0, alpha, beta, 0);

        std::stable_sort(root_moves.begin(), root_moves.end());
        if (res.second == Bound::Timeout)
            return res;
        int score = res.first;
        if (score > alpha && score < beta)
            return res;
        if (time_manager.get_time_elapsed() > 2000)
            report_iteration(depth, false);
        if (score <= alpha)
            alpha = (++fails > 2) ? -INF : std::max(-INF, score - delta);
        else
            beta = (++fails > 2) ? INF : std::min(INF, score + delta);
        delta *= settings.aspiration_scaling;
    }
    return {0, Bound::Timeout};
}

template <bool is_white, bool is_zw, bool is_mate_search, NodeType node_type>
std::pair<int, Bound> Searcher::search(int depth, int ply, int alpha, int beta, int num_extensions) {
    constexpr bool is_root = node_type == NodeType::Root;
    constexpr bool is_pv = is_root || node_type == NodeType::PV;
    if (should_abort()) {
        return {0, Bound::Timeout};
    }
    stack[ply].pv.length = 0;
    stats.seldepth = std::max(ply, stats.seldepth);

    if (is_draw(ply, false)) {
        return {0, Bound::Exact}; // Checks if position is a repeat.
    }
    if constexpr (!is_root){
        if (eg_table){
            std::optional<Tables::Result> table_res= eg_table->probe_res(board);
            if (table_res && *table_res == Tables::Result::DRAW)
                return {0, Bound::Exact};
        }
    }
    
    if (depth <= 0) {
        if constexpr (!is_mate_search) {
            return qsearch<is_white, false>(ply, alpha, beta);
        } else {
            if (alpha >= MATE_BOUND || beta < -MATE_BOUND) {
                // winning mate search
                if (board.king_checked<is_white>()) {
                    int num_moves = board.get_moves<full_search, is_white>(move_arr[ply], true);
                    stats.moves_generated += num_moves;
                    if (num_moves == 0) {
                        return {-Eval::MATE_SCORE + ply, Bound::Exact};
                    }
                }
                return {eval.evaluate(board), Bound::Exact};
            }
            return qsearch<is_white, true>(ply, alpha, beta);
            // losing mate search enteres quiesence!
        }
    }
    long node_count = stats.nodes_evaluated;

    if (ply >= MAX_PLY - 1) {
        return {eval.evaluate(board), Bound::Exact};
    };

    Move best_curr_move;
    int bestscore = -INF;
    Bound bound = Bound::UB;

    uint64_t zob_hash = state_stack.top().hash;
    std::optional<Move> first_move;
    TTProbeResult tt_probe = probe_tt < !is_pv && !is_mate_search > (zob_hash, depth, ply, alpha, beta);
    if (tt_probe.cutoff)
        return {tt_probe.score, tt_probe.bound};
    if (!is_root)
        first_move = tt_probe.tt_move;
    else
        first_move = root_moves[0].pv[0];

    bool king_checked = board.king_checked<is_white>();
    bool may_zugzwang = Eval::can_zugzwang<is_white>(board);
    int standing_pat = eval.evaluate(board);
    // reverse futilty pruning
    // conditions: not PV
    //             not in check
    //             tt move is not capture and exists.
    if constexpr (!is_pv) {
        if (first_move && !king_checked && !board.is_move_capture(first_move.value())) {
            int rfp;
            const int rfp_lim = beta + settings.rfp_depth_scale * depth;
            if (tt_probe.bound == Bound::Exact || tt_probe.bound == Bound::UB) {
                standing_pat = tt_probe.score;
                rfp = standing_pat;
            } else if (tt_probe.bound == Bound::LB && tt_probe.score > rfp_lim) {
                rfp = tt_probe.score;
            } else {
                rfp = standing_pat;
            }
            if (rfp > rfp_lim) {
                return {beta, Bound::LB};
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
            make_nullmove<is_white>(ply);
            std::pair<int, Bound> res =
                search<!is_white, true, is_mate_search, NodeType::CUT>(depth - reduction - 1, ply + 1, -beta, -(beta - 1), num_extensions);
            int eval = -res.first;
            undo_move<is_white>(ply);
            in_null = false;
            if (res.second == Bound::Timeout)
                return res;
            if (eval >= beta) { // even doing nothing is good: prune
                return {beta, Bound::LB};
            }
        }
    }
    // Handle if king is checked or no moves can be made.
    Move prevmove = !is_root ? stack[ply - 1].move : Move();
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
                stats.nodes_search++;
                make_move<is_white>(moveres.move, ply);
                std::pair<int, Bound> res =
                    search<!is_white, is_zw, is_mate_search, NodeType::ALL>(depth - 1 - settings.mc_r, ply + 1, -beta, -(beta - 1), num_extensions);
                undo_move<is_white>(ply);
                if (res.second == Bound::Timeout)
                    return res;

                if (-res.first >= beta) {
                    if (++c >= settings.mc_c) {
                        return {beta, Bound::LB};
                    }
                }
            }
            picker.reset_head(); // redo search for real.
        }
    }

    // Normal move generation.
    while (auto picked = picker.template next<true>()) {
        const auto [i, moveres] = *picked;
        if constexpr (is_root) {
            if (std::find(root_moves.begin(), root_moves.end(), moveres.move) == root_moves.end())
                continue; // a move may be pruned from EGTablebase probing before iterative deepening.
            if (i == 0)
                assert(moveres.move == root_moves[0].pv[0]);
        }
        bool move_quiet = board.is_move_quiet(moveres.move);
        stats.nodes_search++;
        make_move<is_white>(moveres.move, ply);
        

        bool enemy_king_checked = board.king_checked<!is_white>();

        int extension = 0;
        if constexpr (!is_mate_search) {
            extension = calculate_extension(num_extensions, enemy_king_checked);
        } else if (alpha < MATE_BOUND && beta >= -MATE_BOUND) {
            // this branch if we are in a losing mate search.
            // a winning mate search gets no extensions.
            extension = calculate_extension(num_extensions, enemy_king_checked);
        }
        int eval;
        std::pair<int, Bound> res;
        if (i == 0) {
            constexpr NodeType child_node = is_pv ? NodeType::PV : (node_type == NodeType::CUT ? NodeType::ALL : NodeType::CUT);
            res = search<!is_white, is_zw, is_mate_search, child_node>(depth - 1 + extension, ply + 1, -beta, -alpha, num_extensions + extension);
        } else {
            // futility pruning:
            //  if move is quiet, and standing pat + margin*depth < alpha,
            //  if move does not check, it will likely not raise alpha.
            if constexpr (node_type != NodeType::PV && !is_root) {
                uint8_t mt = MoveOrder::get_movetype(moveres.score);
                int margin = settings.futility_pruning_margin;
                if (depth <= 4 && !king_checked && !enemy_king_checked && (standing_pat + margin * depth <= alpha) &&
                    ((mt & (MoveOrder::ScoreType::QUIET_SAFE | MoveOrder::ScoreType::QUIET_UNSAFE)) > 0)) {
                    undo_move<is_white>(ply);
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
            res = search<!is_white, true, is_mate_search, child_node>(depth - 1 + extension - r, ply + 1, -(alpha + 1), -alpha, num_extensions + extension);
            if (res.second == Bound::Timeout) {
                undo_move<is_white>(ply);
                return res;
            }
            eval = -res.first;
            // full search, null window
            if (eval > alpha && r > 0) {
                res = search<!is_white, true, is_mate_search, child_node>(depth - 1 + extension, ply + 1, -(alpha + 1), -alpha, num_extensions + extension);
                if (res.second == Bound::Timeout) {
                    undo_move<is_white>(ply);
                    return res;
                }
                eval = -res.first;
                stats.research_cnt++;
            }

            // pvs kicks in: Full window. //should be nodetype PV here?
            if ((eval > alpha) && (eval < beta)) {
                res = search<!is_white, is_zw, is_mate_search, NodeType::PV>(depth - 1 + extension, ply + 1, -beta, -alpha, num_extensions + extension);
                if (res.second == Bound::Timeout) {
                    undo_move<is_white>(ply);
                    return res;
                }
            }
        }
        eval = -res.first;
        undo_move<is_white>(ply);
        if (res.second == Bound::Timeout)
            return res;
        if (eval > bestscore) {
            bestscore = eval;
            best_curr_move = moveres.move;
        }
        if constexpr (is_root) {
            RootMove &rm = *std::find(root_moves.begin(), root_moves.end(), moveres.move);
            rm.update(eval, stats.nodes_evaluated - node_count);

            if (i == 0 || eval > alpha) {
                bestmove_changes++; //
                rm.update_pv(eval, alpha, beta, stack[ply + 1].pv);
            } else {
                rm.score = -INF;
                // this is okay since we stable sort.
            }
        }
        if (eval >= beta) { // FAIL HIGH.
            tt.store(zob_hash, best_curr_move, score_to_tt(beta, ply), Bound::LB,
                     depth); // Can update hash to curr depth.

            if (move_quiet) {
                killer_moves[ply].insert(moveres.move);
                int bonus = depth * depth;
                PieceType moved_piece = board.get_piece_at(moveres.move.from()).type();
                if constexpr (!is_root)
                    move_history.update<is_white>(moved_piece, moveres.move.to(), bonus);

                countermove_history.update(prevmove, moved_piece, moveres.move.to(), bonus);
                for (int j = picker.index_of_latest_move() - 1; j >= picker.quiet_first(); j--) {
                    if (move_quiet) {
                        // penalize old moves.
                        PieceType moved_piece = board.get_piece_at(move_arr[ply][j].from()).type();
                        move_history.update<is_white>(moved_piece, move_arr[ply][j].to(), -bonus);
                        if constexpr (!is_root) {
                            countermove_history.update(prevmove, moved_piece, move_arr[ply][j].to(), -bonus);
                        }
                    }
                }
            }
            return {beta, Bound::LB}; // This move is too good. The
                                      // minimising player (beta) will never

            // allow the board to go here. we can return.
        }
        if (eval > alpha) { // if alpha is raised, then we have found an exact node.
            alpha = eval;   // if alpha is never raised, the value returned will be an
                            // upper bound.
            bound = Bound::Exact;
            if constexpr (is_pv)
                stack[ply].pv.update(moveres.move, &stack[ply + 1].pv);
        }
    }

    if (picker.processed_count() == 0) {
        if (king_checked) {
            return {-Eval::MATE_SCORE + ply, Bound::Exact};
        } else {
            return {0, Bound::Exact};
        }
    }
    tt.store(zob_hash, bound == Bound::Exact ? best_curr_move : Move(), score_to_tt(alpha, ply), bound, depth);
    return {alpha, bound};
}

template <bool is_white, bool is_mate_search> std::pair<int, Bound> Searcher::qsearch(int ply, int alpha, int beta) {
    if (should_abort()) {
        return {0, Bound::Timeout};
    }
    if (is_draw(ply, true))
        return {0, Bound::Exact};

    // probe EG tablebase.
    // only for draws. for wins/losses we use heuristic.
    if (eg_table){
        auto probe = eg_table->probe_res(board);
        if (probe && *probe == Tables::Result::DRAW)
            return {0, Bound::Exact};
    }

    if (ply >= MAX_PLY - 1) {
        return {eval.evaluate(board), Bound::Exact};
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
            return {beta, Bound::LB};
        }

        // delta futility pruning
        // prune branch if we cannot improve score even with best capture and
        // promotion.
        if (delta_futility_pruning<is_white>(standing_pat, alpha, settings.delta_futility_threshold, board)) {
            return {alpha, Bound::UB};
        }
        alpha = std::max(alpha, standing_pat);
    }
    bool gen_all = in_check;
    MoveOrder::MovePicker<is_white> picker(MoveOrder::MoveGenContext(move_arr[ply], move_heuristic_score[ply], board, tt_move, killer_moves[ply],
                                                                     countermove_history, stack[ply - 1].move, move_history, in_check),
                                           stats.moves_generated);

    while (auto picked = picker.template next<true>(gen_all)) {
        const auto [i, moveres] = *picked;
        uint8_t mt = MoveOrder::get_movetype(moveres.score);
        if (!in_check && mt <= MoveOrder::ScoreType::SEE_BAD)
            break; // do not consider bad captures.
#ifndef NDEBUG
        if (!(in_check ||
              (board.get_piece_at(moveres.move.to()) != Piece::NONE || moveres.move.flag() == Move::MOVEFLAG_pawn_ep_capture || moveres.move.is_promotion()))) {
            picked = picker.template next<true>(gen_all);
        }
#endif
        // delta pruning:
        //  check if delta threshhold is reached
        if ((!in_check) && !(may_zugwang)) {
            int extra = piecevals[board.get_piece_at(moveres.move.to()).type().v];
            extra += piecevals[moveres.move.get_promotion().v]; // doesn't detract pawn
                                                                // value if promotion...
            extra += moveres.move.flag() == Move::MOVEFLAG_pawn_ep_capture ? piecevals[PieceType::PAWN] : 0;
            assert(extra > 0);

            // worth checking branch!
            if (!(standing_pat + extra + settings.delta_futility_threshold > alpha))
                continue;
        }
        // end delta pruning
        stats.nodes_qsearch++;
        make_move<is_white>(moveres.move, ply);
        std::pair<int, Bound> res = qsearch<!is_white, is_mate_search>(ply + 1, -beta, -alpha);
        int eval = -res.first;
        undo_move<is_white>(ply);
        if (res.second == Bound::Timeout)
            return {0, Bound::Timeout};
        if (eval >= beta) {
            if (board.is_move_quiet(moveres.move))
                killer_moves[ply].insert(moveres.move);

            return {beta, Bound::LB};
        }
        alpha = std::max(eval, alpha);
    }
    if (picker.processed_count() == 0 && in_check)
        return {-Eval::MATE_SCORE + ply, Bound::Exact};

    return {alpha, Bound::UB};
}
template <bool is_white> void Searcher::make_nullmove(int ply) {
    Move nullmove = Move(Square::A1, Square::A1, Move::MOVEFLAG_null_move);
    RestoreMoveInfo info = board.do_move<is_white, Move::MOVEFLAG_null_move>(nullmove);
    uint64_t hash = state_stack.top().hash ^ hasher.delta(info.delta);
    tt.prefetch(hash);
    eval.push_move(info.delta, nullmove, board);
    StackEntry &entry = stack[ply];
    entry.move = std::move(nullmove);
    entry.move_info = std::move(info);
    state_stack.push({hash, board.get_num_pieces()}); // same number of pieces due to nullmove
    assert(state_stack.top() == hasher.hash_board(board));
}
template <bool is_white> void Searcher::make_move(Move move, int ply) {
    RestoreMoveInfo info = board.do_move<is_white>(move);
    uint64_t hash = state_stack.top().hash ^ hasher.delta(info.delta);
    tt.prefetch(hash);
    eval.push_move(info.delta, move, board);
    StackEntry &entry = stack[ply];
    entry.move = std::move(move);
    entry.move_info = std::move(info);
    state_stack.push({hash, board.get_num_pieces()});

    // statistics:
    stats.nodes_evaluated++;
    assert(state_stack.top().hash == hasher.hash_board(board));
}

template <bool is_white> void Searcher::undo_move(int ply) {
    Move move = stack[ply].move;
    eval.pop_move();
    board.undo_move<is_white>(stack[ply].move_info, std::move(move));
    state_stack.pop();
}
bool Searcher::should_abort() const {
    return (stats.nodes_evaluated >= nodes_cap) || stop_requested || (!must_finish_search && time_manager.get_should_stop());
}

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

int Searcher::calculate_extension(int num_extensions, bool enemy_king_checked) const {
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
    if (auto maybe_entry = tt.get(hash)) {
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
