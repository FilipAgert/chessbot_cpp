#include "eval/nnue/feature.h"

namespace Eval::NNUE {
int gather_features(FeatureArr &features, Board &board) {
    int ctr = 0;
    uint8_t white_king = BitBoard::one_high(board.get_piece_bb<true>(pieces::king));
    uint8_t black_king = BitBoard::one_high(board.get_piece_bb<false>(pieces::king));
    for (uint8_t i = 0; i < 64; i++) {
        Piece at = board.get_piece_at(i);
        if (at.value != 0) {
            bool is_white = at.get_color() == pieces::white;
            features[ctr++] = Feature{is_white ? white_king : black_king, at.get_type(), is_white, i};
        }
    }
    return ctr;
}
} // namespace Eval::NNUE