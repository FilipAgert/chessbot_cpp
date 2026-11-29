#pragma once
#include "eval/nnue/feature.h"
#include <Eigen/Core>
namespace Eval::NNUE {

// absolute piece-square accumulator
struct APSAcc {
  private:
    Board &board;
    static constexpr int NUM_FEATURES = 64 * 6 * 2;
    int key(Feature);

  public:
    using ValueType = float;
    static constexpr int NUM_HIDDEN = 64;
    using Accumulator = Eigen::Matrix<ValueType, NUM_HIDDEN, 1>;
    using FeatureWeights = Eigen::Matrix<ValueType, NUM_FEATURES, NUM_HIDDEN, Eigen::RowMajor>;

    Accumulator accumulator;
    FeatureWeights weights;

    APSAcc(Board &board, Accumulator &&biases, FeatureWeights &&weights);

    inline void update(int feature, float sign) { accumulator += sign * weights.row(feature).transpose(); }
};
} // namespace Eval::NNUE