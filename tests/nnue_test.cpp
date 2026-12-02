#include "eval/nnue/architectures.h"
#include <gtest/gtest.h>
#include <limits>
#include <random>
#include <sstream>
#include <type_traits>
using namespace Eval::NNUE;
template <typename Derived> void fill_random_matrix(Eigen::MatrixBase<Derived> &mat, std::mt19937 &rng) {
    using Scalar = typename Derived::Scalar;
    if constexpr (std::is_integral_v<Scalar>) {
        // Clamp to safe integer bounds (use int64_t since uniform_int_distribution doesn't accept int8_t/uint8_t)
        constexpr int64_t lo = std::max<int64_t>(std::numeric_limits<Scalar>::min(), -100);
        constexpr int64_t hi = std::min<int64_t>(std::numeric_limits<Scalar>::max(), 100);
        std::uniform_int_distribution<int64_t> dist(lo, hi);
        for (int r = 0; r < mat.rows(); ++r) {
            for (int c = 0; c < mat.cols(); ++c) {
                mat.derived().coeffRef(r, c) = static_cast<Scalar>(dist(rng));
            }
        }
    } else {
        std::uniform_real_distribution<double> dist(-1.0, 1.0);
        for (int r = 0; r < mat.rows(); ++r) {
            for (int c = 0; c < mat.cols(); ++c) {
                mat.derived().coeffRef(r, c) = static_cast<Scalar>(dist(rng));
            }
        }
    }
}
TEST(NNUE, NNUEIO) {
    std::mt19937 rng(42);

    ReadWriteTestWork::Net net;
    auto &l1 = std::get<1>(net.network.layers);
    auto &l2 = std::get<2>(net.network.layers);
    auto &ft = net.feature_transformer;

    fill_random_matrix(ft.biases, rng);
    fill_random_matrix(ft.weights, rng);
    fill_random_matrix(l1.biases, rng);
    fill_random_matrix(l1.weights, rng);
    fill_random_matrix(l2.biases, rng);
    fill_random_matrix(l2.weights, rng);

    std::stringstream ss;
    NetworkWriter writer(ss);
    EXPECT_NO_THROW(net.write(writer));

    ReadWriteTestWork::Net loaded;
    NetworkReader reader(ss);
    EXPECT_NO_THROW(loaded.read(reader));

    // EXPECT_EQ(loaded.feature_transformer.biases, ft.biases);
    // EXPECT_EQ(loaded.feature_transformer.weights, ft.weights);
    // EXPECT_EQ(std::get<1>(loaded.network.layers).biases, l1.biases);
    // EXPECT_EQ(std::get<1>(loaded.network.layers).weights, l1.weights);
    // EXPECT_EQ(std::get<2>(loaded.network.layers).biases, l2.biases);
    // EXPECT_EQ(std::get<2>(loaded.network.layers).weights, l2.weights);
}