#include "eval/eval.h"
namespace Eval {
bool forced_draw_ply(const Board &board) {
    if (board.get_ply_moves() >= 100)
        return true;
    else
        return false;
}
std::optional<int> moves_to_mate(int score) {
    // Negative score should remain negative.
    int dist = abs(abs(score) - MATE_SCORE);
    int move_to_mate = (dist + 1) / 2; // from ply to moves.
    if (move_to_mate < 100) {
        return std::make_optional(move_to_mate * (score / abs(score)));
    } else {
        return {};
    }
}
template <bool is_white> bool side_cannot_win(const Board &board) {
    int num_pieces = board.get_num_pieces<is_white>();
    if (num_pieces > 2)
        return false; // can win

    if (num_pieces == 1)
        return true; // with king only

    return (board.get_piece_bb<is_white>(PieceType::BISHOP) | board.get_piece_bb<is_white>(PieceType::KNIGHT)) > 0;
    // if our only piece is a knight or a bishop, we cannot mate.
}


template bool side_cannot_win<true>(const Board &board);
template bool side_cannot_win<false>(const Board &board);
} // namespace Eval