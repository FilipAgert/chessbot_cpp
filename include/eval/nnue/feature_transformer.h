#pragma once
#include "eval/nnue/feature.h"
#include <Eigen/Core>

namespace Eval::NNUE {
template <typename T>
concept HasKey = requires(Feature feature) {
    { T::key(feature) } -> std::same_as<int>;
};

template <typename Accumulator> struct FeatureTransformer {
    static_assert(HasKey<Accumulator>, "Accumulator must provide static int key(Feature)");

    using Scalar = typename Accumulator::ScalarType;
    using Output = typename Accumulator::Output;

    static constexpr int NUM_FEATURES = Accumulator::NUM_FEATURES;
    static constexpr int SIZE = Accumulator::SIZE;

    using Weights = Eigen::Matrix<Scalar, NUM_FEATURES, N, Eigen::RowMajor>;

    Output biases;
    Weights weights;

    void refresh(Accumulator &acc, const Board &board) const;
    void update(Accumulator &acc, const Feature feature, Scalar sign) const;
};
} // namespace Eval::NNUE