#pragma once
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

template <int N, typename Activation, typename ScalarIn, typename ScalarOut = ScalarIn> struct ActivationLayer {
    using Input = Eigen::Matrix<ScalarIn, N, 1>;
    using Output = Eigen::Matrix<ScalarOut, N, 1>;

    static constexpr int input_size = N;
    static constexpr int output_size = N;

    static Output forward(const Input &input) { return Activation::template apply<ScalarOut>(input); }
};

template <int Nin, int Nout, typename Activation, typename ScalarIn, typename ScalarWeight, typename ScalarOut = ScalarIn> struct DenseLayer {
    using Input = Eigen::Matrix<ScalarIn, Nin, 1>;
    using Output = Eigen::Matrix<ScalarOut, Nout, 1>;

    using Weights = Eigen::Matrix<ScalarWeight, Nout, Nin>;
    using Biases = Eigen::Matrix<ScalarOut, Nout, 1>;

    static constexpr int input_size = Nin;
    static constexpr int output_size = Nout;

    Weights weights;
    Biases biases;

    Output forward(const Input &input) const {
        Output output = biases + weights * input.template cast<ScalarOut>();
        return Activation::template apply<ScalarOut>(output);
    }
};
} // namespace Eval::NNUE