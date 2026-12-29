#include "config.h"
#include "core/board.h"
#include "eval/nnue/architectures.h"
#include "eval/nnue/feature_transformer.h"
#include "eval/nnue/layer.h"
#include "eval/nnue/nnueval.h"
#include "interface/engine.h"
#include "movegen.h"
#include "nnue/implemented.h"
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

TEST(NNUE, TestUpdateMove) {

    std::unique_ptr<NNUEval> eval = load_nnue_from_file(base_nnuefile);
    for (int d = 1; d < 20; d++) {
        Board board("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
        eval->init(board);
        int evalpre = eval->evaluate(board);
        bool w = true;
        for (int i = 0; i < d; i++) {
            std::array<Move, 256> work;
            bool checked = w ? board.king_checked<true>() : board.king_checked<false>();
            w ? board.get_moves<full_search, true>(work, checked) : board.get_moves<full_search, false>(work, checked);
            RestoreMoveInfo info = w ? board.do_move_no_flag<true>(work[0]) : board.do_move_no_flag<false>(work[0]);

            ASSERT_NO_FATAL_FAILURE(eval->push_move(info.delta, work[0], board));

            w = !w;
        }
        int evalpost = eval->evaluate(board);
        Board board2(board.fen_from_state());
        eval->reset();
        eval->init(board2);
        int evalrefresh = eval->evaluate(board2);
        ASSERT_NE(evalpre, evalpost);
        ASSERT_EQ(evalrefresh, evalpost);
    }
}

TEST(NNUE, EvaluateAfterGuiMove) {
    auto eval = load_nnue_from_file(base_nnuefile);
    Engine engine(ConfigSettings{}, SearchSettings{}, *eval, std::shared_ptr<Tables::EGTable>());

    ASSERT_TRUE(engine.set_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"));
    engine.gui_make_move(Move("e2e4"));
    EXPECT_NO_THROW(eval->evaluate(engine.get_board()));
}