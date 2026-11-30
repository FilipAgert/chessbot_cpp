#pragma once
#include "eval/nnue/feature.h"
#include <Eigen/Core>
namespace Eval::NNUE {

// absolute piece-square accumulator
template <typename Scalar, size_t N> struct APSAcc {
    static constexpr int NUM_FEATURES = 64 * 6 * 2;
    using Output = Eigen::Matrix<Scalar, N, 1>;

    static inline constexpr int key(Feature f) {
        constexpr int per_c = NUM_FEATURES / 2;
        return per_c * f.is_white + (f.p - 1) * 64 + f.sq;
    }
    Output output;
};

} // namespace Eval::NNUE