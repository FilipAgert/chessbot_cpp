#pragma once
#include "core/board.h"
#include "core/move.h"
#include <optional>
namespace Eval {
constexpr int MATE_SCORE = 30000;

class Eval {
  public:
    virtual ~Eval() = default;

    /**
     * @brief evaluates board and applies drawish post-processing.
     */
    int evaluate(const Board& board);
    virtual void push_move(const HashDelta &delta, Move move, const Board &board) = 0;
    virtual void pop_move() = 0;
    /**
     * @brief ready evaler for new search. reset state stack and push state of board onto stack.
     *
     */
    virtual void init(const Board &board) = 0;
    virtual void reset() = 0;
    private:
    virtual int evaluate_impl(const Board &board) = 0;
};

/**
 * @brief Checks if draw by ply moves.
 *
 * @param board
 * @return true
 * @return false
 */
bool forced_draw_ply(const Board &board);
/**
 * @brief If score has mate, checks how many moves are left until mate (not plys)
 *
 * @param score
 * @return std::optional<int>
 */
std::optional<int> moves_to_mate(int score);
/**
 * @brief CHecks if draw by insufficient mating material
 *
 * @param board
 * @return true
 * @return false
 */
bool insufficient_mating_material(const Board &board);

template <bool is_white> bool can_zugzwang(const Board &board) {
    return board.occupancy<is_white>() == (board.get_piece_bb<is_white>(PieceType::KING) | board.get_piece_bb<is_white>(PieceType::PAWN));
}
} // namespace Eval