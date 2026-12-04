#pragma once
#include "eval/nnue/feature.h"
#include "nnue/network_io.h"
#include <Eigen/Core>
namespace Eval::NNUE {

// absolute piece-square accumulator
template <typename Scalar, size_t N> struct APSAcc {
    static constexpr std::string_view name = "APSACC";
    static constexpr int NUM_FEATURES = 64 * 6 * 2;
    static constexpr int input_size = NUM_FEATURES;
    static constexpr int output_size = N;
    static constexpr bool WHITE_RELATIVE = true;
    using Output = Eigen::Matrix<Scalar, output_size, 1>;
    using ScalarType = Scalar;

    static inline constexpr int key(Feature f) {
        constexpr int per_c = NUM_FEATURES / 2;
        assert(f.p >= 1 && f.p <= 6);
        return per_c * f.is_white + (f.p - 1) * 64 + f.sq;
    }
    Output output;
    static void write(NetworkWriter &writer) {
        writer.header(name);
        writer.value("WHITE_RELATIVE", static_cast<int>(WHITE_RELATIVE));
        writer.value("INPUT_SIZE", input_size);
        writer.value("OUTPUT_SIZE", output_size);
    }
    static void read(NetworkReader &reader) {
        reader.expect(name);
        reader.expect_value("WHITE_RELATIVE", static_cast<int>(WHITE_RELATIVE));
        reader.expect_value("INPUT_SIZE", input_size);
        reader.expect_value("OUTPUT_SIZE", output_size);
    }
};

} // namespace Eval::NNUE