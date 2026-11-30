#include "eval/nnue/feature_transformer.h"
#include "nnue/feature.h"

namespace Eval::NNUE {
template <typename Accumulator> void FeatureTransformer<Accumulator>::refresh(Accumulator &acc, const Board &board) const {
    std::vector<Feature> features = gather_features(board);
    acc.output = weights;
    for (Feature feature : features) {
        int key = Accumulator::key(feature);
        acc.output += weights.row(key).transpose();
    }
}
template <typename Accumulator> void FeatureTransformer<Accumulator>::update(Accumulator &acc, const Feature feature, Scalar sign) const {
    acc.output += sign * weights.row(Accumulator::key(feature)).transpose();
}
} // namespace Eval::NNUE