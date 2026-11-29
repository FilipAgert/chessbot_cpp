#include "eval/nnue/accumulator.h"
#include "nnue/feature.h"

namespace Eval::NNUE {

int APSAcc::key(Feature f) {
    constexpr int per_c = NUM_FEATURES / 2;
    return per_c * f.is_white + (f.p - 1) * 64 + f.sq;
}
APSAcc::APSAcc(Board &board, Accumulator &&biases, FeatureWeights &&weights) : board(board), weights(std::move(weights)) {
    std::vector<Feature> gathered = gather_features(board);
    accumulator = std::move(biases);
    for (auto feature : gathered) {
        int idx = key(feature);
        accumulator += weights.row(idx).transpose();
    }
}
} // namespace Eval::NNUE