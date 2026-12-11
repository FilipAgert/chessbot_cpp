#pragma once
#include "eval/nnue/network_io.h"
#include "quantization.h"
#include <Eigen/Core>
#include <type_traits>

namespace Eval::NNUE {
struct Identity {
    static constexpr int input_size = 1;
    static constexpr int output_size = 1;
    static constexpr std::string_view name = "Identity";
    template <typename ScalarOut, typename Derived> static auto apply(const Eigen::MatrixBase<Derived> &x) { return x.template cast<ScalarOut>().eval(); }

    static void read(NetworkReader &reader) { reader.expect(name); }
    static void write(NetworkWriter &writer) { writer.header(name); }
};
struct ClippedReLU {
    static constexpr int input_size = 1;
    static constexpr int output_size = 1;

    static constexpr std::string_view name = "ClippedReLU";
    template <typename ScalarOut, typename Derived> static auto apply(const Eigen::MatrixBase<Derived> &x) {
        if constexpr (std::is_floating_point_v<ScalarOut>) {
            return x.cwiseMax(0).cwiseMin(1).template cast<ScalarOut>().eval();

        } else {
            return x.cwiseMax(0).cwiseMin(127).template cast<ScalarOut>().eval();
        }
    }
    static void read(NetworkReader &reader) { reader.expect(name); }
    static void write(NetworkWriter &writer) { writer.header(name); }
};
struct SqClippedReLU {
    static constexpr int input_size = 1;
    static constexpr int output_size = 1;
    static constexpr std::string_view name = "SqClippedReLU";
    template <typename ScalarOut, typename Derived> static auto apply(const Eigen::MatrixBase<Derived> &x) {
        if constexpr (std::is_floating_point_v<ScalarOut>) {
            return x.cwiseMax(0).cwiseMin(1).template cast<ScalarOut>().eval();

        } else {
            auto c = x.cwiseMax(0).cwiseMin(127).array();
            return ((c * c) / 127).template cast<ScalarOut>.matrix().eval();
        }
    }
    static void read(NetworkReader &reader) { reader.expect(name); }
    static void write(NetworkWriter &writer) { writer.header(name); }
};
struct QuantMoid4 {
    static constexpr int input_size = 1;
    static constexpr int output_size = 1;
    static constexpr std::string_view name = "QuantMoid4";
    // https://official-stockfish.github.io/docs/nnue-pytorch-wiki/docs/nnue.html#quantmoid4
    template <typename ScalarOut, typename Derived> static auto apply(const Eigen::MatrixBase<Derived> &x) {
        if constexpr (std::is_floating_point_v<ScalarOut>) {
            return (1.0f / ((-4.0f * x.array()).exp() + 1.0f)).eval();
        } else {
            auto xa = x.array();
            auto term = (xa.abs().min(127) - 127).square() / 256;
            return (xa > 0).select(126 - term, term).matrix();
        }
    }
    static void read(NetworkReader &reader) { reader.expect(name); }
    static void write(NetworkWriter &writer) { writer.header(name); }
};
template <double k> struct Sigmoid {
    static constexpr int input_size = 1;
    static constexpr int output_size = 1;
    static constexpr std::string_view name = "Sigmoid";
    template <typename ScalarOut, typename Derived> static auto apply(const Eigen::MatrixBase<Derived> &x) {
        auto xa = x.array();
        auto term = 1. / (1 + (-k * xa).exp());
        return term.eval();
    }
    static void read(NetworkReader &reader) {
        reader.expect(name);
        reader.expect_value("K", k);
    }
    static void write(NetworkWriter &writer) {
        writer.header(name);
        writer.value("K", k);
    }
};
template <int N, typename Activation> struct ActivationOp {
    static constexpr int input_size = N;
    static constexpr int output_size = N;
    static void read(NetworkReader &reader) { Activation::read(reader); }
    static void write(NetworkWriter &writer) { Activation::write(writer); }

    template <typename ScalarOut, typename Derived> static auto apply(const Eigen::MatrixBase<Derived> &x) { return Activation::template apply<ScalarOut>(x); }
};

template <int N, typename Operation, typename ScalarIn, typename ScalarOut = ScalarIn> struct TransformLayer {
    static_assert(N % Operation::input_size == 0, "Input size must be divisible by operation input size.");

    using Input = Eigen::Matrix<ScalarIn, N, 1>;

    static constexpr int input_size = N;
    static constexpr int output_size = (N / Operation::input_size) * Operation::output_size;
    static constexpr int num_params = 0;

    using Output = Eigen::Matrix<ScalarOut, output_size, 1>;
    static void read(NetworkReader &reader) {
        reader.expect("TRANSFORM");
        reader.expect_value("INPUT_SIZE", input_size);
        reader.expect_value("OUTPUT_SIZE", output_size);
        reader.expect("OPERATION");
        Operation::read(reader);
    }
    static void write(NetworkWriter &writer) {
        writer.header("TRANSFORM");
        writer.value("INPUT_SIZE", input_size);
        writer.value("OUTPUT_SIZE", output_size);
        writer.header("OPERATION");
        Operation::write(writer);
    }
    static Output forward(const Input &input) { return Operation::template apply<ScalarOut>(input); }
};

template <int N> struct MaxPool {
    static constexpr std::string_view name = "MAXPOOL";
    static constexpr int input_size = N;
    static constexpr int output_size = 1;

    template <typename ScalarOut, typename Derived> static auto apply(const Eigen::MatrixBase<Derived> &x) {
        constexpr int M = Derived::SizeAtCompileTime;

        static_assert(M % input_size == 0, "size of vector must be divisible by input size.");

        Eigen::Matrix<ScalarOut, M / input_size, 1> result;

        for (int i = 0; i < M / input_size; ++i) {
            result(i) = static_cast<ScalarOut>(x.template segment<input_size>(i * input_size).maxCoeff());
        }

        return result;
    }
    static void read(NetworkReader &reader) {
        reader.expect(name);
        reader.expect_value("INPUT_SIZE", input_size);
        reader.expect_value("OUTPUT_SIZE", output_size);
    }
    static void write(NetworkWriter &writer) {
        writer.header(name);
        writer.value("INPUT_SIZE", input_size);
        writer.value("OUTPUT_SIZE", output_size);
    }
};

template <int N> struct AveragePool {
    static constexpr std::string_view name = "AVERAGEPOOL";
    static constexpr int input_size = N;
    static constexpr int output_size = 1;
    static void read(NetworkReader &reader) {
        reader.expect(name);
        reader.expect_value("INPUT_SIZE", input_size);
        reader.expect_value("OUTPUT_SIZE", output_size);
    }
    static void write(NetworkWriter &writer) {
        writer.header(name);
        writer.value("INPUT_SIZE", input_size);
        writer.value("OUTPUT_SIZE", output_size);
    }

    template <typename ScalarOut, typename Derived> static auto apply(const Eigen::MatrixBase<Derived> &x) {
        constexpr int M = Derived::SizeAtCompileTime;

        static_assert(M % input_size == 0, "size of vector must be divisible by input size.");

        Eigen::Matrix<ScalarOut, M / input_size, 1> result;

        for (int i = 0; i < M / input_size; ++i) {
            result(i) = static_cast<ScalarOut>(x.template segment<input_size>(i * input_size).mean());
        }

        return result;
    }
};

template <int N> struct ProdPool {
    static constexpr std::string_view name = "PRODPOOL";
    static constexpr int input_size = N;
    static constexpr int output_size = 1;

    static_assert(N == 2, "ProdPool should only have two inputs.");

    template <typename ScalarOut, typename Derived> static auto apply(const Eigen::MatrixBase<Derived> &x) {
        constexpr int M = Derived::SizeAtCompileTime;

        static_assert(M % input_size == 0, "size of vector must be divisible by input size.");

        Eigen::Matrix<ScalarOut, M / input_size, 1> result;

        for (int i = 0; i < M / input_size; ++i) {
            auto segment = x.template segment<input_size>(i * input_size);

            result(i) = static_cast<ScalarOut>(segment(0) * segment(1));
        }

        return result;
    }
    static void read(NetworkReader &reader) {
        reader.expect(name);
        reader.expect_value("INPUT_SIZE", input_size);
        reader.expect_value("OUTPUT_SIZE", output_size);
    }
    static void write(NetworkWriter &writer) {
        writer.header(name);
        writer.value("INPUT_SIZE", input_size);
        writer.value("OUTPUT_SIZE", output_size);
    }
};

// A dense layer is a linear operation (matrix multiplication) plus a nonlinear layer after.
template <int Nin, int Nout, typename PostOp, typename ScalarIn, typename ScalarWeight, typename ScalarOut_ = ScalarIn,
          typename ScalarAcc = std::conditional_t<std::is_integral_v<ScalarOut_>, int32_t, ScalarOut_>, bool shift_output = true>
struct DenseLayer {
    using Input = Eigen::Matrix<ScalarIn, Nin, 1>;

    using Weights = Eigen::Matrix<ScalarWeight, Nout, Nin>;
    using Biases = Eigen::Matrix<ScalarAcc, Nout, 1>;
    using ScalarOut = ScalarOut_;
    using WeightScalar = ScalarWeight;
    static constexpr int input_size = Nin;
    static constexpr int dense_output_size = Nout;
    static constexpr int num_params = input_size * dense_output_size + dense_output_size;

    static_assert(Nout % PostOp::input_size == 0, "Dense output size must be divisible by PostOp input size.");

    static constexpr int output_size = (Nout / PostOp::input_size) * PostOp::output_size;

    static constexpr int branching_ratio = input_size / output_size;

    using Output = Eigen::Matrix<ScalarOut, output_size, 1>;

    Weights weights;
    Biases biases;

    Output forward(const Input &input) const {
        auto x = biases + weights.template cast<ScalarAcc>() * input.template cast<ScalarAcc>();
        // replace later with hand written instruction using vector instruciton.
        if constexpr (shift_output && std::is_integral_v<ScalarWeight>) {
            constexpr int shift = QuantScale<ScalarWeight>::weight_shift;
            if constexpr (shift > 0) {
                auto unscaled = x.unaryExpr([](ScalarAcc v) { return v >> shift; });
                return PostOp::template apply<ScalarOut>(unscaled);
            }
        }

        return PostOp::template apply<ScalarOut>(x);
    }
    void read(NetworkReader &reader) {
        reader.expect("DENSE");
        reader.expect_value("INPUT_SIZE", input_size);
        reader.expect_value("OUTPUT_SIZE", output_size);
        reader.expect("POSTOP");
        PostOp::read(reader);
        constexpr double s_A = QuantScale<ScalarIn>::activation;
        constexpr double s_W = QuantScale<ScalarWeight>::weight;
        constexpr double s_O = QuantScale<ScalarOut>::activation;

        reader.read_matrix("BIASES", biases, s_W * s_O);
        reader.read_matrix("WEIGHTS", weights, (s_W * s_O) / s_A);
    }

    void write(NetworkWriter &writer) const {
        writer.header("DENSE");
        writer.value("INPUT_SIZE", input_size);
        writer.value("OUTPUT_SIZE", output_size);
        writer.header("POSTOP");
        PostOp::write(writer);
        writer.write_matrix("BIASES", biases);
        writer.write_matrix("WEIGHTS", weights);
    }
};
} // namespace Eval::NNUE