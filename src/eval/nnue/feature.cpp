#include "eval/nnue/feature.h"
#include "coordinate.h"
#include "core/piece.h"
namespace Eval::NNUE {
std::vector<Feature> gather_features(const Board &board) {
    std::vector<Feature> out;

    BB wking = (board.get_piece_bb<true>(PieceType::KING));
    BB bking = (board.get_piece_bb<false>(PieceType::KING));
    uint8_t white_king = BitBoard::lsb(wking);
    uint8_t black_king = BitBoard::lsb(bking);
    for (Square sq : ALL_SQUARES) {
        Piece at = board.get_piece_at(sq);
        if (at != Piece::NONE) {
            bool is_white = at.color() == Color::WHITE;
            out.push_back(Feature{is_white ? white_king : black_king, at.type(), is_white, sq});
        }
    }
    return out;
}
} // namespace Eval::NNUE
