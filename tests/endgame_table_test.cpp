#include <gtest/gtest.h>
#include "tables/kpk.h"

namespace {

void fen_test(const std::string& fen, const std::string& res) {
    Board board(fen);
    std::optional<Tables::Result> probed = Tables::probe(board);
    if (!res.empty()) {
        ASSERT_TRUE(probed.has_value()) << "Expected value for FEN: " << fen;
    } else {
        ASSERT_FALSE(probed.has_value()) << "Expected std::nullopt for FEN: " << fen;
    }

    if (probed) {
        Tables::Result r = *probed;
        if (res == "w") {
            ASSERT_EQ(r, Tables::Result::WHITE) << "FEN: " << fen;
        } else if (res == "b") {
            ASSERT_EQ(r, Tables::Result::BLACK) << "FEN: " << fen;
        } else if (res == "d") {
            ASSERT_EQ(r, Tables::Result::DRAW) << "FEN: " << fen;
        } else {
            FAIL() << "Wrong expected result string: " << res;
        }
    }
}

} // namespace

TEST(KPK_TABLE, generation) {
    ASSERT_NO_THROW(Tables::precompute_kpk());
}

TEST(KPK_TABLE, WHITE_WINS) {
    // Basic pawn marches & king support
    fen_test("8/8/8/8/8/8/P1k5/K7 w - - 0 1", "w");
    fen_test("8/8/3P4/8/8/8/2k5/K7 w - - 0 1", "w");


    // Outside the square of the pawn (Black king too far to catch it)
    fen_test("8/8/8/2P3k1/8/8/8/K7 w - - 0 1", "w");

    // Rook-file (a-file) pawn when White king is in front & tempo favors White
    fen_test("K7/P7/2k5/8/8/8/8/8 w - - 0 1", "w");

    // Promotion with check / protected queen
    fen_test("8/P7/8/8/8/8/1K6/7k w - - 0 1", "w");
    fen_test("8/P7/8/8/8/8/8/1K5k w - - 0 1", "w");
    fen_test("8/1KPk4/8/8/8/8/8/8 w - - 0 1", "w");
}

TEST(KPK_TABLE, DRAWS) {
    // Existing case
    fen_test("8/8/8/8/8/8/P1k5/K7 b - - 0 1", "d");

    // Black king inside the square of the pawn
    fen_test("8/8/5k2/2P5/8/8/8/K7 w - - 0 1", "d");
    fen_test("8/8/6k1/2P5/8/8/8/K7 b - - 0 1", "d");

    // Classic rook-pawn (a-file) stalemate / fortress draw
    fen_test("k7/P7/1K6/8/8/8/8/8 b - - 0 1", "d");
    fen_test("k7/P7/8/K7/8/8/8/8 w - - 0 1", "d");

    // Direct opposition where defending side holds
    fen_test("8/8/4k3/8/4P3/8/4K3/8 w - - 0 1", "d");

    // Pawn about to be captured by Black king (undefended)
    fen_test("8/8/8/8/8/3k4/4P3/6K1 b - - 0 1", "d");
}

TEST(KPK_TABLE, BLACK_WINS) {
    // Existing case (note: verify whether your engine treats non-white pawns as KPK)
    fen_test("8/8/8/8/8/8/2kp4/K7 b - - 0 1", "b");
}

TEST(KPK_TABLE, NULLOPT_PIECE_COUNT_AND_TYPES) {
    // Starting position (too many pieces)
    fen_test("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", "");

    // Only 2 pieces (K vs K)
    fen_test("8/8/8/4k3/8/8/8/4K3 w - - 0 1", "");

    // 4 pieces (K+P vs K+P)
    fen_test("8/8/8/4k3/8/4p3/4P3/4K3 w - - 0 1", "");

    // 4 pieces (K+P vs K+R)
    fen_test("8/8/8/4k3/8/4P3/8/4K2r w - - 0 1", "");

    // 3 pieces, but 3rd piece is NOT a pawn
    fen_test("8/8/8/4k3/8/8/8/4K2Q w - - 0 1", ""); // KQ vs K
    fen_test("8/8/8/4k3/8/8/8/4K2R w - - 0 1", ""); // KR vs K
    fen_test("8/8/8/4k3/8/8/8/4K2B w - - 0 1", ""); // -> use "" (fixed below)
}