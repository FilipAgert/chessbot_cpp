#include "constants.h"
#include "core/board.h"
#include "core/move.h"
#include "movegen.h"
#include "search/moveorder.h"
#include "utils/input_reader.h"
#include <cassert>
#include <gtest/gtest.h>
#include <iostream>
#include <string>
#include <vector>
template <typename T> inline void do_not_optimize(T const &value) { asm volatile("" : : "r,m"(value) : "memory"); }
// Helper to run differential check on every move in a given FEN
template <bool is_white> void benchmark_see_fens(const std::vector<std::string> &fens, double seconds_per_fen = 1.0) {
    using Clock = std::chrono::steady_clock;
    using Duration = std::chrono::duration<double>;

    uint64_t total_old_iters = 0;
    uint64_t total_new_iters = 0;
    double total_old_time = 0.0;
    double total_new_time = 0.0;

    std::cout << std::fixed << std::setprecision(2);
    std::cout << "Benchmarking SEE (" << seconds_per_fen << "s per FEN per implementation)\n";
    std::cout << "-------------------------------------------------------------------------\n";
    std::array<Move, max_legal_moves> work{};

    for (size_t i = 0; i < fens.size(); ++i) {
        Board board(fens[i]);
        bool in_check = board.king_checked<is_white>();
        int n_moves = board.get_moves<full_search, is_white>(work, in_check); // or pseudo-legal

        if (n_moves == 0) {
            std::cout << "FEN #" << i + 1 << ": No legal moves, skipping.\n";
            continue;
        }

        // --- Benchmark Old SEE ---
        uint64_t old_iters = 0;
        int64_t sink_old = 0;
        auto start_old = Clock::now();
        double elapsed_old = 0.0;

        while (elapsed_old < seconds_per_fen) {
            // Batch in chunks of 64 passes so Clock::now() overhead doesn't skew timing
            for (int batch = 0; batch < 64; ++batch) {
                for (size_t i = 0; i < n_moves; i++) {
                    Move m = work[i];
                    auto [val, quiet] = MoveOrder::see<is_white>(m, board);
                    sink_old += val + quiet;
                    ++old_iters;
                }
            }
            elapsed_old = Duration(Clock::now() - start_old).count();
        }
        do_not_optimize(sink_old);

        // --- Benchmark New SEE (Bitboard) ---
        uint64_t new_iters = 0;
        int64_t sink_new = 0;
        auto start_new = Clock::now();
        double elapsed_new = 0.0;

        while (elapsed_new < seconds_per_fen) {
            for (int batch = 0; batch < 64; ++batch) {
                for (int i = 0; i < n_moves; i++) {
                    Move m = work[i];
                    auto [val, quiet] = MoveOrder::see_bb<is_white>(m, board);
                    sink_new += val + quiet;
                    ++new_iters;
                }
            }
            elapsed_new = Duration(Clock::now() - start_new).count();
        }
        do_not_optimize(sink_new);

        double old_mops = (old_iters / elapsed_old) / 1e6; // Million calls/sec
        double new_mops = (new_iters / elapsed_new) / 1e6;
        double speedup = new_mops / old_mops;

        total_old_iters += old_iters;
        total_new_iters += new_iters;
        total_old_time += elapsed_old;
        total_new_time += elapsed_new;

        std::cout << "FEN #" << i + 1 << " (" << n_moves << " moves)\n"
                  << "  Old SEE : " << std::setw(7) << old_mops << " M calls/s (" << old_iters << " calls)\n"
                  << "  New SEE : " << std::setw(7) << new_mops << " M calls/s (" << new_iters << " calls)\n"
                  << "  Speedup : " << speedup << "x\n\n";
    }

    if (total_old_iters > 0 && total_new_iters > 0) {
        double avg_old_mops = (total_old_iters / total_old_time) / 1e6;
        double avg_new_mops = (total_new_iters / total_new_time) / 1e6;
        double overall_speedup = avg_new_mops / avg_old_mops;

        std::cout << "=========================================================================\n";
        std::cout << "OVERALL:\n"
                  << "  Old SEE : " << std::setw(7) << avg_old_mops << " M calls/s\n"
                  << "  New SEE : " << std::setw(7) << avg_new_mops << " M calls/s\n"
                  << "  Gain    : " << overall_speedup << "x faster (" << ((overall_speedup - 1.0) * 100.0) << "% throughput increase)\n";
    }
}
template <bool is_white> void verify_see_on_fen(const std::string &fen) {
    Board board(fen);
    bool in_check = board.king_checked<is_white>();
    std::array<Move, max_legal_moves> work{};
    int n_moves = board.get_moves<full_search, is_white>(work, in_check); // or pseudo-legal
    for (size_t i = 0; i < n_moves; i++) {
        Move m = work[i];
        // Optional: skip moves where king captures into check if see_bb doesn't check king safety
        auto [score_ref, quiet_ref] = MoveOrder::see<is_white>(m, board);
        auto [score_bb, quiet_bb] = MoveOrder::see_bb<is_white>(m, board);
        if (score_ref != score_bb) {
            (void)MoveOrder::see_bb<is_white>(m, board);
            std::cerr << "MISMATCH on FEN: " << fen << "\n"
                      << "Move: " << m.toString() << "\n"
                      << "see (ref): " << score_ref << " vs see_bb: " << score_bb << "\n";
            ASSERT_EQ(score_ref, score_bb);
        }
    }
}

TEST(see_tests, test1) { verify_see_on_fen<false>("r4rk1/pbnpq1pp/1p1p1n2/3p1p2/2P2N2/P3B1P1/1P2PPBP/R2Q1RK1 b - - 3 13"); }
TEST(see_tests, test2) { verify_see_on_fen<true>("r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10"); }
TEST(see_tests, test3) { verify_see_on_fen<true>("rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8"); }
TEST(see_tests, test4) { verify_see_on_fen<false>("r2q1rk1/pP1p2pp/Q4n2/bbp1p3/Np6/1B3NBn/pPPP1PPP/R3K2R b KQ - 0 1"); }
TEST(see_tests, test5) { verify_see_on_fen<true>("r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1"); }
TEST(see_tests, test6) { verify_see_on_fen<true>("8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1"); }
TEST(see_tests, test7) { verify_see_on_fen<true>("r2q1rk1/p3bppp/2pp1n2/1N2n3/4PNb1/4B3/PPP1BPPP/R2Q1RK1 w - - 0"); }
TEST(see_tests, speed1) {
    benchmark_see_fens<false>({"r4rk1/pbnpq1pp/1p1p1n2/3p1p2/2P2N2/P3B1P1/1P2PPBP/R2Q1RK1 b - - 3 13",
                               "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", "r2q1rk1/pP1p2pp/Q4n2/bbp1p3/Np6/1B3NBn/pPPP1PPP/R3K2R b KQ - 0 1",
                               "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1"},
                              0.1);
}
TEST(see_tests, test_large) {
    std::vector<Utils::Position> positions = Utils::read_dataset("data/quiet-labeled.epd", 100000);
    for (auto pos : positions) {
        Board b;
        if (!b.read_fen(pos.fen))
            continue;

        if (b.get_turn_color() == pieces::white)
            verify_see_on_fen<true>(pos.fen);
        else
            verify_see_on_fen<false>(pos.fen);
    }
}
