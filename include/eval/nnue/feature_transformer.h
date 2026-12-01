#pragma once
#include "eval/nnue/feature.h"
#include "eval/nnue/network_io.h"
#include "eval/nnue/quantization.h"
#include <Eigen/Core>

namespace Eval::NNUE {
template <typename T>
concept HasKey = requires(Feature feature) {
    { T::key(feature) } -> std::same_as<int>;
};

template <typename Accumulator, typename ScalarWeight = typename Accumulator::ScalarType> struct FeatureTransformer {
    static_assert(HasKey<Accumulator>, "Accumulator must provide static int key(Feature)");

    using ScalarAcc = typename Accumulator::ScalarType;
    using WeightType = ScalarWeight;
    using Output = typename Accumulator::Output;

    static constexpr int input_size = Accumulator::input_size;
    static constexpr int output_size = Accumulator::output_size;

    using Weights = Eigen::Matrix<ScalarWeight, input_size, output_size, Eigen::RowMajor>;

    Output biases;
    Weights weights;

    void refresh(Accumulator &acc, const Board &board) const;
    void update(Accumulator &acc, const Feature feature, int8_t sign) const;

    void write(NetworkWriter &writer) const {
        writer.header("ACCUMULATOR");
        Accumulator::write(writer);

        writer.write_matrix("BIASES", biases);
        writer.write_matrix("WEIGHTS", weights);
    }

    void read(NetworkReader &reader) {
        Accumulator::read(reader);
        reader.expect_value("INPUT_SIZE", input_size);
        reader.expect_value("OUTPUT_SIZE", output_size);
        constexpr double scale = QuantScale<ScalarAcc>::activation;
        reader.read_matrix("BIASES", biases, scale);
        reader.read_matrix("WEIGHTS", weights, scale);
    }
};
} // namespace Eval::NNUE