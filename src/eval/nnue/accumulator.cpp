#include "eval/nnue/accumulator.h"
#include "nnue/feature.h"

namespace Eval::NNUE {

template <typename Scalar, size_t N> int APSAcc<Scalar, N>::key(Feature f) {
    constexpr int per_c = NUM_FEATURES / 2;
    return per_c * f.is_white + (f.p - 1) * 64 + f.sq;
}
template <typename Scalar, size_t N>
APSAcc<Scalar, N>::APSAcc(Board &board, Accumulator &&biases_, FeatureWeights &&weights)
    : board(board), biases(std::move(biases_)), weights(std::move(weights)) {
    std::vector<Feature> gathered = gather_features(board);
    accumulator = biases;
    for (auto feature : gathered) {
        int idx = key(feature);
        accumulator += weights.row(idx).transpose();
    }
}
} // namespace Eval::NNUE