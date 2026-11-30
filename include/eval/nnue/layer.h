#pragma once
#include "eval/nnue/network_io.h"
#include <Eigen/Core>

namespace Eval::NNUE {
struct Identity {
    template <typename ScalarOut, typename Derived> static auto apply(const Eigen::MatrixBase<Derived> &x) { return x.template cast<ScalarOut>().eval(); }
};
struct ClippedReLU {
    template <typename ScalarOut, typename Derived> static auto apply(const Eigen::MatrixBase<Derived> &x) {
        return x.template cast<ScalarOut>().cWiseMax(0).cWiseMin(127).eval();
    }
};
struct QuantMoid4 {
    // https://official-stockfish.github.io/docs/nnue-pytorch-wiki/docs/nnue.html#quantmoid4
    template <typename ScalarOut, typename Derived> static auto apply(const Eigen::MatrixBase<Derived> &x) {
        auto xa = x.array();
        auto term = (xa.abs().min(127.0f) - 127.0f).square() / 256.0f;
        return (xa > 0.0f).select(126.0f - term, term).matrix();
    }
};
template <double k> struct Sigmoid {
    template <typename ScalarOut, typename Derived> static auto apply(const Eigen::MatrixBase<Derived> &x) {
        auto xa = x.array();
        auto term = 1. / (1 + (-k * xa).exp());
        return term.eval();
    }
};
template <int N, typename Activation> struct ActivationOp {
    static constexpr int input_size = N;
    static constexpr int output_size = N;
    template <typename ScalarOut, typename Derived> static auto apply(const Eigen::MatrixBase<Derived> &x) { return Activation::template apply<ScalarOut>(x); }
};

template <int N, typename Operation, typename ScalarIn, typename ScalarOut = ScalarIn> struct TransformLayer {
    static_assert(N % Operation::input_size == 0, "Input size must be divisible by operation input size.");

    using Input = Eigen::Matrix<ScalarIn, N, 1>;

    static constexpr int input_size = N;
    static constexpr int output_size = (N / Operation::input_size) * Operation::output_size;

    using Output = Eigen::Matrix<ScalarOut, output_size, 1>;
    template <typename Stream> void read(Stream &stream) {}        // no-op
    template <typename Stream> void write(Stream &stream) const {} // no-op
    static Output forward(const Input &input) { return Operation::template apply<ScalarOut>(input); }
};

template <int N> struct MaxPool {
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
};

template <int N> struct AveragePool {
    static constexpr int input_size = N;
    static constexpr int output_size = 1;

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
};

// A dense layer is a linear operation (matrix multiplication) plus a nonlinear layer after.
template <int Nin, int Nout, typename PostOp, typename ScalarIn, typename ScalarWeight, typename ScalarOut = ScalarIn> struct DenseLayer {
    using Input = Eigen::Matrix<ScalarIn, Nin, 1>;

    using Weights = Eigen::Matrix<ScalarWeight, Nout, Nin>;
    using Biases = Eigen::Matrix<ScalarOut, Nout, 1>;

    static constexpr int input_size = Nin;
    static constexpr int dense_output_size = Nout;

    static_assert(Nout % PostOp::input_size == 0, "Dense output size must be divisible by PostOp input size.");

    static constexpr int output_size = (Nout / PostOp::input_size) * PostOp::output_size;

    static constexpr int branching_ratio = input_size / output_size;

    using Output = Eigen::Matrix<ScalarOut, output_size, 1>;

    Weights weights;
    Biases biases;

    Output forward(const Input &input) const {
        auto x = biases + weights * input.template cast<ScalarOut>();

        return PostOp::template apply<ScalarOut>(x);
    }
    void read(NetworkReader &reader) {
        reader.expect("BIASES");
        reader.read_matrix(biases);

        reader.expect("WEIGHTS");
        reader.read_matrix(weights);
    }

    void write(NetworkWriter &writer) const {
        writer.header("BIASES");
        writer.write_matrix(biases);

        writer.header("WEIGHTS");
        writer.write_matrix(weights);
    }
};
} // namespace Eval::NNUE