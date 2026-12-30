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

Board kpk_board(int wking, int bking, int wpawn, bool white_to_move) {
    Board board;
    board.clear_board();
    board.add_piece<true>(PieceType::KING, Square(wking));
    board.add_piece<true>(PieceType::PAWN, Square(wpawn));
    board.add_piece<false>(PieceType::KING, Square(bking));
    if ((board.get_turn_color() == Color::WHITE) != white_to_move)
        board.change_turn();
    return board;
}

bool is_legal_kpk(int wking, int bking, int wpawn, bool white_to_move) {
    if (wking == wpawn || bking == wpawn) return false;

    // Kings on the same or adjacent squares.
    if (Square(wking).adjacent(Square(bking))) return false;

    // White to move while Black is already in check from the pawn.
    const bool pawn_checks = bking / 8 - wpawn / 8 == 1 && std::abs(bking % 8 - wpawn % 8) == 1;
    return !(white_to_move && pawn_checks);
}
} // namespace

TEST(KPK_TABLE, generation) {
    ASSERT_NO_THROW(Tables::precompute_kpk());
}

TEST(KPK_TABLE, FILE_MIRRORING) {
    for (int wpawn = 8; wpawn < 56; ++wpawn) {
        if (wpawn % 8 > 3) continue; // e-h are covered by the mirror

        for (int wking = 0; wking < 64; ++wking) {
            for (int bking = 0; bking < 64; ++bking) {
                for (bool wtm : {true, false}) {
                    if (!is_legal_kpk(wking, bking, wpawn, wtm)) continue;

                    const auto a = Tables::probe(kpk_board(wking, bking, wpawn, wtm));
                    const auto b = Tables::probe(kpk_board(wking ^ 7, bking ^ 7, wpawn ^ 7, wtm));

                    ASSERT_TRUE(a.has_value() && b.has_value());
                    ASSERT_TRUE(*a == *b)
                        << "wking=" << wking << " bking=" << bking
                        << " wpawn=" << wpawn << " wtm=" << wtm;
                }
            }
        }
    }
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