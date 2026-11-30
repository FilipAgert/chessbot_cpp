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
    using Output = Eigen::Matrix<Scalar, N, 1>;
    using FeatureWeights = Eigen::Matrix<Scalar, NUM_FEATURES, N, Eigen::RowMajor>;

    Output output;
    Output biases;
    FeatureWeights weights;

    APSAcc(Board &board, Output &&biases, FeatureWeights &&weights);

    inline void update(int feature, Scalar sign) { output += sign * weights.row(feature).transpose(); }
};
} // namespace Eval::NNUE