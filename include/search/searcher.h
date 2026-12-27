#pragma once
#include "core/board.h"
#include "core/move.h"
#include "core/zobrist.h"
#include "countermove_history.h"
#include "eval/eval.h"
#include "killers.h"
#include "search/TT.h"
#include "search/history.h"
#include "search/info.h"
#include "search/moveorder.h"
#include "search/state_history.h"
#include "search/types.h"

#include "search/parameters.h"
#include "search/time_manager.h"
#include "utils/stack.h"
#include <array>
#include <atomic>
#include <functional>
#include <limits>
#include <optional>

struct SearchStatistics {
    int seldepth = 0;

    long int reductions_total = 0;
    long int reductions_cnt = 0;
    long int research_cnt = 0;

    long int moves_generated = 0;
    long int nodes_evaluated = 0;
    long int nodes_search = 0;
    long int nodes_qsearch = 0;
};

enum class NodeType : uint8_t { Root, PV, CUT, ALL };

struct Limits {
    TimeControl time;
    std::optional<int> depth = {};
    std::optional<long> nodes = {};
    bool ponder = false;
};

struct SearchResult {
    std::optional<Move> bestmove;
    std::optional<Move> pondermove;
    int score = 0;
    int depth = 0;
};
struct PVMoves {
    std::array<Move, MAX_PLY> moves;
    size_t length = 0;

    void push_back(Move move);
    void update(Move move, const PVMoves *childpv);
    bool empty() const;

    Move *begin();
    Move *end();
    const Move *begin() const;
    const Move *end() const;
};
struct StackEntry {

    PVMoves pv;
    Move move;
    RestoreMoveInfo move_info;

    void clear();
};

struct RootPvMoves : std::vector<Move> {
    RootPvMoves();
};

/**
 * @brief struct containing moves at the root. The scores are -INF for non-pv nodes.
 *
 */
struct RootMove {
    explicit RootMove(Move m);

    bool operator<(const RootMove &other) const;
    bool operator==(const Move &m) const;

    int score = -INF, prev_score = -INF;
    long int effort = 0, prev_effort = 0;
    bool inexact_lower = false, inexact_upper = false;
    bool prev_inexact_lower = false, prev_inexact_upper = false;
    RootPvMoves pv, previous_pv;

    void update(int score, int effort);

    void update_pv(int score, int alpha, int beta, const PVMoves &moves);

    /**
     * @brief Takes thes scores effort pv etc and move it to previous.
     * Called at the start of each iteration.
     *
     */
    void shift_to_previous();

    /**
     * @brief Picks frmo current and previous, whichever is exact, and sets it into current.
     *
     */
    void shift_to_exact();
};

using RootMoves = std::vector<RootMove>;

struct SearchSettings {
    // aspiration
    bool enable_aspiration = true;
    int initial_aspiration_window = Parameters::ASPIRATION_WINDOW;
    float aspiration_scaling = Parameters::ASPIRATION_SCALING;

    // main search parameters
    // LMR
    float reduction_offset = Parameters::REDUCTION_OFFSET;
    float reduction_mult = Parameters::REDUCTION_MULT;

    // reverse futility pruning
    int rfp_depth_scale = Parameters::RFP_DEPTH_SCALE;

    // futility pruning
    int futility_pruning_margin = Parameters::FUTILITY_PRUNING_MARGIN;

    // null move pruning
    int nullmove_r = Parameters::NULLMOVE_R;

    // multicut pruning
    int mc_r = Parameters::MC_R;
    int mc_m = Parameters::MC_M;
    int mc_c = Parameters::MC_C;
    
    // see quiet pruning
    int see_quiet_prune_lin = Parameters::see_quiet_prune_lin;
    int see_quiet_prune_const = Parameters::see_quiet_prune_const;

    // q search parameters
    int delta_futility_threshold = Parameters::DELTA_THRESHHOLD;

};

class Searcher {
  public:
    Searcher(Eval::Eval &, TranspositionTable &, TimeManager &, const std::atomic<bool> &stop, std::function<void(InfoMsg &&)> on_info, SearchSettings);
    void search(const Board &root, const StateStack &state_stack, const Limits &limits);
    void ponderhit();
    void new_game(); // clears move_history, killers; called on ucinewgame
    /**
     * @brief Sets new search settings.
     *
     * @param settings
     */
    void set_settings(SearchSettings &&settings);

    const RootMove &get_rootmove(Move move) const;
    const RootMove &get_bestmove() const;

  private:
    // Search methods
    template <bool is_white> void iterative_deepening(const Limits &limits);
    template <bool is_white> int mate_search(int score, int depth);

    template <bool is_white> std::pair<int, Bound> aspiration_search(int preveval, int depth);
    /**
     * @brief Alpha beta pruning. This is quite complicated. alpha is the maximal guaranteed score
     * that the maximising player (white) can achive. Beta is the minimum guaranteed score that the
     * minimising player (black) can achive. This results in searching fewer branches. The reason is
     * that if the minimising player can GUARANTEE a score lower than the maximum score the
     * maximising player can achieve, then there is not point of searching this branch.
     *
     *
     * @param[in] depth Depth to go to. Breaks when depth is 0.
     * @param [in] ply - Number of ply moves deep. 0 is root node and counting up.
     * @param[[TODO:direction]] alpha Maximum guaranteed score of maximising player.
     * @param[[TODO:direction]] beta Minimum guaranteeds core of minimising player
     * @param[in] num_extensions - number of move extensions performed so far
     * @return Pair of the eval and bound type.
     */
    template <bool is_white, bool is_zw, bool is_matesearch = false, NodeType node_type>
    std::pair<int, Bound> search(int depth, int ply, int alpha, int beta, int num_extensions);
    /**
     * @brief Quiesence search. Only evaluates captures
     * @param [in] ply - Number of ply moves deep. 0 is root node and counting up.
     * @param[in] alpha Maximum guaranteed score of maximising player.
     * @param[in] beta Minimum guaranteeds core of minimising player
     * @return Score of current state.
     */
    template <bool is_white, bool is_mate_search> std::pair<int, Bound> qsearch(int ply, int alpha, int beta);

    template <bool is_white> void make_nullmove(int ply);
    template <bool is_white> void make_move(Move move, int ply);
    template <bool is_white> void undo_move(int ply);

    void reset_killers();
    bool should_abort() const;
    int reduction(int depth, int i) const;
    void precompute_reduction();
    /**
     * @brief Computes the extension for this move
     *
     * @param[in] move move played
     * @param[in] Order of move in search.
     * @param[in] num_extensions number of extensions previously performed
     * @return move extensions
     */
    int calculate_extension(int num_extensions, bool enemy_king_checked) const;
    /**
     * @brief Returns true if this board state has occured already in the tree. This means that if
     * the zobroist hash is already in the game stack. It is okay with just one and not thrice,
     * since its easier and since the state is deterministic anyway.
     *
     * @return true if this position already occured.
     */
    bool is_repetition(int ply);

    /**
     * @brief Checks if drawn. If in quiesence is true, we do not check for ply-moves or board repetitions since these do not occur in qsearch
     (modolu repeated king checking?)
     *
     * @param ply
     * @param in_quiesence
     * @return true
     * @return false
     */
    bool is_draw(int ply, bool in_quiesence);
    template <bool can_cutoff> TTProbeResult probe_tt(uint64_t hash, int depth, int ply, int &alpha, int &beta);
    /**
     * @brief Call after search completed and pv sorted.
     *
     * @param score
     * @param alpha
     * @param beta
     * @param moves
     * @return bool if pv updated.
     */
    bool report_iteration(int depth, bool timed_out);

    // definitions
    static constexpr int REDUCTION_DEPTH_CAP = 64;

    // Communicate with engine
    const std::atomic<bool> &stop_requested;
    std::function<void(InfoMsg &&)> on_info;

    // private members
    Eval::Eval &eval;
    TranspositionTable &tt;
    const Zobrist &hasher = Zobrist::instance();
    TimeManager &time_manager;

    StateStack state_stack;
    Board board;
    History move_history;
    CounterMoveHistory countermove_history;

    std::array<std::array<Move, max_legal_moves>, MAX_PLY> move_arr;
    std::array<std::array<MoveOrder::MoveScore, max_legal_moves>, MAX_PLY> move_heuristic_score;
    std::array<KillerMoves, MAX_PLY> killer_moves;
    std::array<std::array<int, max_legal_moves>, REDUCTION_DEPTH_CAP> reductions; // move reductions.
                                                                                  //
    std::vector<StackEntry> stack;

    SearchStatistics stats = {};
    SearchSettings settings;

    // private flags and similar
    RootMoves root_moves;
    bool in_null = false;
    bool must_finish_search = false;
    long nodes_cap = std::numeric_limits<long>::max();
    int bestmove_changes;
};