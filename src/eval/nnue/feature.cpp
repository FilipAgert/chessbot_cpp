#include "eval/nnue/feature.h"

namespace Eval::NNUE {
std::vector<Feature> gather_features(const Board &board) {
    std::vector<Feature> out;

    BB wking = (board.get_piece_bb<true>(pieces::king));
    BB bking = (board.get_piece_bb<false>(pieces::king));
    uint8_t white_king = BitBoard::lsb(wking);
    uint8_t black_king = BitBoard::lsb(bking);
    for (uint8_t i = 0; i < 64; i++) {
        Piece at = board.get_piece_at(i);
        if (at.value != 0) {
            bool is_white = at.get_color() == pieces::white;
            out.push_back(Feature{is_white ? white_king : black_king, at.get_type(), is_white, i});
        }
    }
    return out;
}
} // namespace Eval::NNUE
