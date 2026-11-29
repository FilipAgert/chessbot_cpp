#include "eval/nnue/accumulator.h"

namespace Eval::NNUE {
int gather_features(FeatureArr &features, Board &board) {
    int ctr = 0;
    for (uint8_t i = 0; i < 64; i++) {
        Piece at = board.get_piece_at(i);
        if (at.value != 0) {
            features[ctr++] = Feature{at.get_type(), at.get_color() == pieces::white, i};
        }
    }
    return ctr;
}
} // namespace Eval::NNUE