#ifndef MOVEORDER_H
#define MOVEORDER_H

#include "core/board.h"
#include "core/move.h"
#include "search/countermove_history.h"
#include "search/history.h"
#include "search/killers.h"
#include "search/parameters.h"
#include "utils/constants.h"
#include <optional>
#include <utility>
namespace MoveOrder {
/**
 * @brief For ordering moves.
 * 1. TT moves always go first
 * 2. Loud move: Static exchange evaluation > 0. Sorted by SEE.
 * 3. Loud move: SEE = 0.
 * 4. Killer moves.
 * 5. Quiet SAFE MOVES (See >= 0) (Sorted by history).
 * 6. Loud moves: SEE < 0.
 * 7. Quiet unsafe moves (See < 0)
 *
 * Within bucket 2&3, we sort higher if its a killer move, even if see score is smaller.
 * Bucket 5. sorted by history
 * BUcket 6. sorted by see score
 * Bucket 7. sorted by history.
 * This is solved by
 */
enum class MoveScore : uint32_t {};
namespace ScoreType {
constexpr uint8_t TT = 0b10000000;
constexpr uint8_t SEE = 0b01000000;
constexpr uint8_t SEE_NEUTRAL = 0b00100000;
constexpr uint8_t KILLER = 0b00010000;
constexpr uint8_t QUIET_SAFE = 0b00001000;
constexpr uint8_t SEE_BAD = 0b00000100;
constexpr uint8_t QUIET_UNSAFE = 0b00000001;
}; // namespace ScoreType
constexpr MoveScore make_score(int16_t score, uint8_t movetype) { return MoveScore((uint32_t(movetype) << 16) | uint16_t(score ^ 0x8000)); }

constexpr uint8_t get_movetype(MoveScore s) { return uint32_t(s) >> 16; }

template <bool is_white> std::pair<int16_t, bool> see_bb(Move move, Board &board);
template <bool is_white> std::pair<int16_t, bool> see(Move move, Board &board);
static const std::array<uint16_t, 7> moveorder_piecevals = {0, std::numeric_limits<int16_t>::max() / 2, 900, 500, 300, 300, 100};
/**
 * @brief Rate move by Heuristics
 *
 * @param[in] move move to be rated
 * @param[in] board board
 * @return score of move to sort by
 */
template <bool is_white> MoveScore move_heuristics(const std::array<int, 7> &piecevals, Move &move, Board &board, BB enemy_pawn_atk_bb, const History &history);
template <bool is_white>
void move_heuristics(std::array<Move, max_legal_moves> &moves, std::array<MoveScore, max_legal_moves> &scores, size_t num_moves, Board &board,
                     std::optional<Move> tt_move, const History &history, const KillerMoves killers);
struct PickedMove {
    Move move;
    MoveScore score;
};
struct MoveGenContext {
    std::array<Move, max_legal_moves> &moves_work;
    std::array<MoveScore, max_legal_moves> &scores_work;
    Board &board;
    std::optional<Move> tt_move;
    KillerMoves killers;
    const CounterMoveHistory countermove_history;
    Move prevmove;
    const History &history;
    bool in_check;
};

template <bool is_white> class MovePicker {
  private:
    enum class MovePickerState {
        TT_MOVE,
        GEN_CAPTURES,
        GOOD_CAPTURES,
        KILLERS,
        GEN_QUIETS,
        GOOD_QUIETS,
        BAD_CAPTURES,
        BAD_QUIETS,
        DONE,
    };

    std::array<Move, max_legal_moves> &moves_work;
    std::array<MoveScore, max_legal_moves> &scores_work;
    Board &board;
    std::optional<Move> tt_move;
    KillerMoves killers;
    Move prevmove;
    const CounterMoveHistory countermove_history;
    const History &history;
    bool in_check;

    int moves_done_ = 0;
    int current_index_ = 0;
    int sorted_count_ = 0;
    int num_captures = 0;
    int see_good_end = 0;
    int see_bad_start = 0;
    int quiet_start = 0;
    int quiet_stop = 0;
    int killer_idx = 0;

    long &num_moves_generated;
    bool generated_captures = false;
    bool generated_quiets = false;
    MovePickerState state;

  public:
    MovePicker<is_white>(MoveGenContext &&ctx, long &num_moves_generated)
        : moves_work(ctx.moves_work), scores_work(ctx.scores_work), board(ctx.board), tt_move(ctx.tt_move), killers(ctx.killers), prevmove(ctx.prevmove),
          countermove_history(ctx.countermove_history), history(ctx.history), in_check(ctx.in_check), num_moves_generated(num_moves_generated),
          state(MovePickerState::TT_MOVE) {}

    /**
     * @brief Gets next move in list sorted by score
     * @tparam destructive: true -> invalidates score array but faster. false -> retains score array. Use false in multicut pruning.
     * @param gen_all: flag if generate quiet moves, or if only generating captures.
     * @return std::pair<size_t, PickedMove>  index of and move/movescore.
     */
    template <bool destructive> std::optional<std::pair<uint8_t, PickedMove>> next(bool gen_all = true);

    inline int quiet_first() { return quiet_start; }
    int index_of_latest_move() { return current_index_ - 1; }

    template <bool destructive> PickedMove select_best(int start, int stop);

    /**
     * @brief Reset counter to 0
     *
     */
    void reset_head();

    /**
     * @brief Gets how many moves processed so far.
     *
     * @return int
     */
    int processed_count() const;

    /**
     * @brief Fully sorts the list.
     *
     */
    void sort();

    ~MovePicker();
};

extern template class MovePicker<true>;
extern template class MovePicker<false>;
}; // namespace MoveOrder
#endif
