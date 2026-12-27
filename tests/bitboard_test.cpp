#include <gtest/gtest.h>

#include <cstdint>

#include "core/bitboard.h"

namespace {

using BitBoard::bitscan_backward;
using BitBoard::bitscan_forward;

constexpr BB rank_mask(int rank) {
    return static_cast<BB>(0xFFULL) << (rank * 8);
}

constexpr BB file_mask(int file) {
    BB mask = 0;
    for (int rank = 0; rank < 8; ++rank) {
        mask |= (BB{1} << (rank * 8 + file));
    }
    return mask;
}

// Expected inclusive forward fill (rank `r` through rank 7) for bits set in `bb`.
BB expected_forward_fill(BB bb) {
    BB expected = 0;
    for (int rank = 0; rank < 8; ++rank) {
        if (bb & rank_mask(rank)) {
            for (int target = rank; target < 8; ++target) {
                expected |= (bb & rank_mask(rank)) << ((target - rank) * 8);
            }
        }
    }
    return expected;
}

// Expected inclusive backward fill (rank `r` down to rank 0) for bits set in `bb`.
BB expected_backward_fill(BB bb) {
    BB expected = 0;
    for (int rank = 0; rank < 8; ++rank) {
        if (bb & rank_mask(rank)) {
            for (int target = 0; target <= rank; ++target) {
                expected |= (bb & rank_mask(rank)) >> ((rank - target) * 8);
            }
        }
    }
    return expected;
}

}  // namespace

TEST(BitBoardScanTest, EmptyBoard) {
    EXPECT_EQ(bitscan_forward(BB{0}), BB{0});
    EXPECT_EQ(bitscan_backward(BB{0}), BB{0});
}

TEST(BitBoardScanTest, FullBoard) {
    constexpr BB full = ~BB{0};
    EXPECT_EQ(bitscan_forward(full), full);
    EXPECT_EQ(bitscan_backward(full), full);
}

TEST(BitBoardScanTest, SingleBitForwardFloodsToRank7) {
    for (int sq = 0; sq < 64; ++sq) {
        const BB input = BB{1} << sq;
        const BB actual = bitscan_forward(input);
        const int rank = sq / 8;
        const int file = sq % 8;

        const BB expected = (file_mask(file) & expected_forward_fill(rank_mask(rank)));
        EXPECT_EQ(actual, expected) << "Failed for square " << sq;
    }
}

TEST(BitBoardScanTest, SingleBitBackwardFloodsToRank0) {
    for (int sq = 0; sq < 64; ++sq) {
        const BB input = BB{1} << sq;
        const BB actual = bitscan_backward(input);
        const int rank = sq / 8;
        const int file = sq % 8;

        const BB expected = (file_mask(file) & expected_backward_fill(rank_mask(rank)));
        EXPECT_EQ(actual, expected) << "Failed for square " << sq;
    }
}

TEST(BitBoardScanTest, EdgeRanksSingleBits) {
    const BB a1 = BB{1} << 0;
    const BB h1 = BB{1} << 7;
    const BB a8 = BB{1} << 56;
    const BB h8 = BB{1} << 63;

    EXPECT_EQ(bitscan_forward(a1), file_mask(0));
    EXPECT_EQ(bitscan_backward(a1), a1);

    EXPECT_EQ(bitscan_forward(h1), file_mask(7));
    EXPECT_EQ(bitscan_backward(h1), h1);

    EXPECT_EQ(bitscan_forward(a8), a8);
    EXPECT_EQ(bitscan_backward(a8), file_mask(0));

    EXPECT_EQ(bitscan_forward(h8), h8);
    EXPECT_EQ(bitscan_backward(h8), file_mask(7));
}

TEST(BitBoardScanTest, MultipleBitsAndOverlappingFills) {
    const BB input = (BB{1} << 9) | (BB{1} << 27) | (BB{1} << 42);

    EXPECT_EQ(bitscan_forward(input), expected_forward_fill(input));
    EXPECT_EQ(bitscan_backward(input), expected_backward_fill(input));
}

TEST(BitBoardScanTest, IsIdempotent) {
    const BB input = (BB{1} << 12) | (BB{1} << 38);

    const BB fwd_once = bitscan_forward(input);
    EXPECT_EQ(bitscan_forward(fwd_once), fwd_once);

    const BB bwd_once = bitscan_backward(input);
    EXPECT_EQ(bitscan_backward(bwd_once), bwd_once);
}