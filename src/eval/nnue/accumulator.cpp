#include "eval/nnue/accumulator.h"
#include "nnue/feature.h"

namespace Eval::NNUE {
APSAcc::APSAcc(Board &board) : board(board) {
    std::vector<Feature> gathered = gather_features(board);
    for (auto feature : gathered) {
        features[feature.is_white][feature.p - 1][feature.sq] = true;
    }
}
} // namespace Eval::NNUE