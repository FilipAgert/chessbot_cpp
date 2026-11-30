#pragma once
#include "eval/nnue/feature.h"
#include "eval/nnue/network_io.h"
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

    static constexpr int input_size = Accumulator::input_size;
    static constexpr int output_size = Accumulator::output_size;

    using Weights = Eigen::Matrix<Scalar, input_size, output_size, Eigen::RowMajor>;

    Output biases;
    Weights weights;

    void refresh(Accumulator &acc, const Board &board) const;
    void update(Accumulator &acc, const Feature feature, Scalar sign) const;

    void write(NetworkWriter &writer) const {
        writer.header("ACCUMULATOR");
        Accumulator::write(writer);
        writer.value("INPUT_SIZE", input_size);
        writer.value("OUTPUT_SIZE", output_size);
        writer.header("BIASES");
        writer.write_matrix(biases);

        writer.header("WEIGHTS");
        writer.write_matrix(weights);
    }

    void read(NetworkReader &reader) const {
        Accumulator::read(reader);
        reader.expect_value("INPUT_SIZE", input_size);
        reader.expect_value("OUTPUT_SIZE", output_size);
        reader.expect("BIASES");
        reader.read_matrix(biases);

        reader.expect("WEIGHTS");
        reader.read_matrix(weights);
    }
};
} // namespace Eval::NNUE