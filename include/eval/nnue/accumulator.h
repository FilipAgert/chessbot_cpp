#pragma once
#include "eval/nnue/feature.h"
#include <Eigen/Core>
namespace Eval::NNUE {

// absolute piece-square accumulator
template <typename Scalar, size_t N> struct APSAcc {
  private:
    Board &board;
    static constexpr int NUM_FEATURES = 64 * 6 * 2;
    int key(Feature);

  public:
    using Accumulator = Eigen::Matrix<Scalar, N, 1>;
    using FeatureWeights = Eigen::Matrix<Scalar, NUM_FEATURES, N, Eigen::RowMajor>;

    Accumulator accumulator;
    Accumulator biases;
    FeatureWeights weights;

    APSAcc(Board &board, Accumulator &&biases, FeatureWeights &&weights);

    inline void update(int feature, Scalar sign) { accumulator += sign * weights.row(feature).transpose(); }
};
} // namespace Eval::NNUE