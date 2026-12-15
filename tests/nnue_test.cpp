#include "config.h"
#include "core/board.h"
#include "eval/nnue/architectures.h"
#include "eval/nnue/feature_transformer.h"
#include "eval/nnue/layer.h"
#include "eval/nnue/nnueval.h"
#include "interface/engine.h"
#include "movegen.h"
#include "searcher.h"
#include <fstream>
#include <gtest/gtest.h>
#include <limits>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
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

    EXPECT_EQ(loaded.feature_transformer.biases, ft.biases);
    EXPECT_TRUE(loaded.feature_transformer.weights.isApprox(ft.weights));
    EXPECT_EQ(std::get<1>(loaded.network.layers).biases, l1.biases);
    EXPECT_EQ(std::get<1>(loaded.network.layers).weights, l1.weights);
    EXPECT_EQ(std::get<2>(loaded.network.layers).biases, l2.biases);
    EXPECT_EQ(std::get<2>(loaded.network.layers).weights, l2.weights);
}

TEST(NNUE, QuantizedForwardPassCloseSmall) {
    constexpr size_t L1_size = 64;
    constexpr size_t OUTSIZE = 1;
    using AccumulatorScalar = float;
    using Acc = APSAcc<AccumulatorScalar, L1_size>;
    using FT = FeatureTransformer<Acc, AccumulatorScalar>;
    using Layer0 = TransformLayer<L1_size, ClippedReLU, float, float>;
    using Layer1 = DenseLayer<L1_size, OUTSIZE, Identity, float, float, float, float>;
    using Net = NNUE<FT, Network<Layer0, Layer1>, 32>;

    Net float_net;

    std::mt19937 rng(42);

    auto &l1 = std::get<1>(float_net.network.layers);
    auto &ft = float_net.feature_transformer;

    fill_random_matrix(ft.biases, rng);
    fill_random_matrix(ft.weights, rng);
    fill_random_matrix(l1.biases, rng);
    fill_random_matrix(l1.weights, rng);
    ft.biases = ft.biases.cwiseAbs();
    ft.weights = ft.weights.cwiseAbs();
    l1.biases = l1.biases.cwiseAbs();
    l1.weights = l1.weights.cwiseAbs();

    // 2. Serialize float network and load into quantized Network1::Net
    //    (NetworkReader scales FLOAT weights automatically if configured in read())
    std::stringstream ss;
    NetworkWriter writer(ss);
    EXPECT_NO_THROW(float_net.write(writer));

    // 3. Create accumulators for both networks and enable a subset of active features
    using AccumulatorScalarQuant = int16_t;
    using AccQuant = APSAcc<AccumulatorScalarQuant, L1_size>;
    using FTQuant = FeatureTransformer<AccQuant, AccumulatorScalarQuant>;
    using ActScalar = uint8_t;   // clipped re lu clips to this.
    using WeightScalar = int8_t; // weights can be negative.
    using AccScalar = int32_t;   // dot products. need 2^32 since \sum 2^8*2^8 does not fit in 2^16.
    using Layer0Quant = TransformLayer<L1_size, ClippedReLU, AccumulatorScalarQuant, ActScalar>;
    using Layer1Quant = DenseLayer<L1_size, OUTSIZE, Identity, ActScalar, WeightScalar, int32_t, AccScalar>;
    using NetQuant = NNUE<FTQuant, Network<Layer0Quant, Layer1Quant>, 32>;
    NetQuant quant_net;
    NetworkReader reader(ss);
    EXPECT_NO_THROW(quant_net.read(reader));

    Acc float_acc;
    AccQuant quant_acc;

    // Reset / clear accumulators (adjust method names if needed, e.g., clear() / reset(ft))
    float_acc.output = Acc::Output::Zero();
    quant_acc.output = AccQuant::Output::Zero();

    constexpr int input_size = Acc::input_size;
    std::uniform_int_distribution<int> feat_dist(0, input_size - 1);

    // Enable ~30 random features (typical chess piece-square feature count)
    Board board("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    float_net.feature_transformer.refresh(float_acc, board);
    quant_net.feature_transformer.refresh(quant_acc, board);

    // 4. Forward pass through both networks and assert outputs are close
    const auto float_out = float_net.evaluate(float_acc, true); // or forward(float_acc)
    const auto quant_out = quant_net.evaluate(quant_acc, true); // or forward(quant_acc)

    // Quantization introduces rounding error across layers, so use a realistic tolerance
    EXPECT_NEAR(static_cast<double>(float_out), static_cast<double>(quant_out), 1);
}
TEST(NNUE, QuantizedForwardPassClose) {
    std::mt19937 rng(42);

    // 1. Create and populate the float reference network
    ReadWriteTestWork::Net float_net;
    auto &l1 = std::get<1>(float_net.network.layers);
    auto &l2 = std::get<2>(float_net.network.layers);
    auto &l3 = std::get<3>(float_net.network.layers);
    auto &ft = float_net.feature_transformer;

    fill_random_matrix(ft.biases, rng);
    fill_random_matrix(ft.weights, rng);
    fill_random_matrix(l1.biases, rng);
    fill_random_matrix(l1.weights, rng);
    fill_random_matrix(l2.biases, rng);
    fill_random_matrix(l2.weights, rng);
    fill_random_matrix(l3.biases, rng);
    fill_random_matrix(l3.weights, rng);

    ft.biases = ft.biases.cwiseAbs();
    ft.weights = ft.weights.cwiseAbs();
    l1.biases = l1.biases.cwiseAbs();
    l1.weights = l1.weights.cwiseAbs();
    l2.biases = l2.biases.cwiseAbs(); // to have better range.
    l2.weights = l2.weights.cwiseAbs();
    l3.biases = l3.biases.cwiseAbs();
    l3.weights = l3.weights.cwiseAbs();
    // 2. Serialize float network and load into quantized Network1::Net
    //    (NetworkReader scales FLOAT weights automatically if configured in read())
    std::stringstream ss;
    NetworkWriter writer(ss);
    EXPECT_NO_THROW(float_net.write(writer));
    Network1::Net quant_net;
    NetworkReader reader(ss);
    EXPECT_NO_THROW(quant_net.read(reader));

    // 3. Create accumulators for both networks and enable a subset of active features
    using FloatAcc = typename ReadWriteTestWork::Net::FeatureTransformer::Accumulator;
    using QuantAcc = typename Network1::Net::FeatureTransformer::Accumulator;

    FloatAcc float_acc;
    QuantAcc quant_acc;

    // Reset / clear accumulators (adjust method names if needed, e.g., clear() / reset(ft))
    float_acc.output = FloatAcc::Output::Zero();
    quant_acc.output = QuantAcc::Output::Zero();

    constexpr int input_size = FloatAcc::input_size;
    std::uniform_int_distribution<int> feat_dist(0, input_size - 1);

    // Enable ~30 random features (typical chess piece-square feature count)
    Board board("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    float_net.feature_transformer.refresh(float_acc, board);
    quant_net.feature_transformer.refresh(quant_acc, board);

    // 4. Forward pass through both networks and assert outputs are close
    const auto float_out = float_net.evaluate(float_acc, true); // or forward(float_acc)
    const auto quant_out = quant_net.evaluate(quant_acc, true); // or forward(quant_acc)

    // Quantization introduces rounding error across layers, so use a realistic tolerance
    EXPECT_NEAR(static_cast<double>(float_out), static_cast<double>(quant_out), 1);
}

TEST(NNUE, TestReadPython) {
    Network1::Net net;
    std::string path = "tools/nnue_training/model1.dat";
    std::ifstream file(path, std::ios::in);
    if (!file.is_open()) {
        throw std::runtime_error("Failed to open file: " + std::string(path));
    }
    NetworkReader reader(file);
    ASSERT_NO_THROW(net.read(reader));
}

TEST(NNUE, TestUpdateMove) {
    std::string path = "tools/nnue_training/model1.dat";
    std::ifstream file(path, std::ios::in);
    if (!file.is_open()) {
        throw std::runtime_error("Failed to open file: " + std::string(path));
    }
    NetworkReader reader(file);
    NNUEval eval = NNUEval::template create<Network1::Net>(reader);
    for (int d = 1; d < 20; d++) {
        Board board("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
        eval.init(board);
        int evalpre = eval.evaluate(board);
        bool w = true;
        for (int i = 0; i < d; i++) {
            std::array<Move, 256> work;
            bool checked = w ? board.king_checked<true>() : board.king_checked<false>();
            w ? board.get_moves<full_search, true>(work, checked) : board.get_moves<full_search, false>(work, checked);
            RestoreMoveInfo info = w ? board.do_move_no_flag<true>(work[0]) : board.do_move_no_flag<false>(work[0]);

            ASSERT_NO_FATAL_FAILURE(eval.push_move(info.delta, work[0], board));

            w = !w;
        }
        int evalpost = eval.evaluate(board);
        Board board2(board.fen_from_state());
        eval.reset();
        eval.init(board2);
        int evalrefresh = eval.evaluate(board2);
        ASSERT_NE(evalpre, evalpost);
        ASSERT_EQ(evalrefresh, evalpost);
    }
}

TEST(NNUE, EvaluateAfterGuiMove) {
    std::string path = "tools/nnue_training/model1.dat";
    std::ifstream file(path, std::ios::in);
    if (!file.is_open()) {
        throw std::runtime_error("Failed to open file: " + std::string(path));
    }
    NetworkReader reader(file);
    NNUEval eval = NNUEval::template create<Network1::Net>(reader);
    Engine engine(ConfigSettings{}, SearchSettings{}, eval);

    ASSERT_TRUE(engine.set_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"));
    engine.gui_make_move(Move("e2e4"));
    EXPECT_NO_THROW(eval.evaluate(engine.get_board()));
}