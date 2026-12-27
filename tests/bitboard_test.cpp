#include <gtest/gtest.h>

#include <cstdint>

#include "core/bitboard.h"
#include "core/coordinate.h"
#include <ranges>

namespace {

using BitBoard::all_bits_above;
using BitBoard::all_bits_below;
using BitBoard::bitscan_backward;
using BitBoard::bitscan_forward;
using BitBoard::flip_180;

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

BB expected_all_bits_above_topmost(BB bb) {
    if (bb == 0) {
        return 0;
    }
    Rank top_rank= Rank::FIRST;
    bool set = false;
    for (Rank rank : ALL_RANKS | std::views::reverse) {
        if (bb & rank.bitboard()) {
            set = true;
            top_rank = rank;
            break;
        }
    }
    if (!set || top_rank  == Rank::EIGHT) {
        return 0;
    }
    return expected_forward_fill(top_rank.next_rank().bitboard());
}

BB expected_all_bits_below_bottommost(BB bb) {
    if (bb == 0) {
        return 0;
    }
    Rank bottom_rank = Rank::EIGHT;
    bool set = false;
    for (Rank rank : ALL_RANKS) {
        if (bb & rank.bitboard()) {
            set = true;
            bottom_rank = rank;
            break;
        }
    }
    if (!set || bottom_rank == Rank::FIRST) {
        return 0;
    }
    return expected_backward_fill(bottom_rank.prev_rank().bitboard());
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
TEST(BitBoardTopmostMaskTest, EmptyAndFullBoard) {
    constexpr BB full = ~BB{0};

    EXPECT_EQ(all_bits_above(BB{0}), BB{0});
    EXPECT_EQ(all_bits_below(BB{0}), BB{0});

    EXPECT_EQ(all_bits_above(full), BB{0});
    EXPECT_EQ(all_bits_below(full), BB{0});
}

TEST(BitBoardTopmostMaskTest, SingleBitAllSquares) {
    for (int sq = 0; sq < 64; ++sq) {
        const BB input = BB{1} << sq;
        static_assert(std::is_same_v<decltype(all_bits_above(BB{1} << 63)), uint64_t>);
        static_assert(std::is_same_v<decltype(expected_all_bits_above_topmost(BB{1} << 63)), uint64_t>);
        EXPECT_EQ(all_bits_above(input), expected_all_bits_above_topmost(input))
            << "above failed for sq " << sq;
        EXPECT_EQ(all_bits_below(input), expected_all_bits_below_bottommost(input))
            << "below failed for sq " << sq;
    }
}

TEST(BitBoardTopmostMaskTest, EdgeRanks) {
    EXPECT_EQ(all_bits_above(rank_mask(0)), ~rank_mask(0));
    EXPECT_EQ(all_bits_below(rank_mask(0)), BB{0});

    EXPECT_EQ(all_bits_above(rank_mask(7)), BB{0});
    EXPECT_EQ(all_bits_below(rank_mask(7)), ~rank_mask(7));
}

TEST(BitBoardTopmostMaskTest, MultipleBitsSpanningRanksAndFiles) {
    // b2 (rank 1), d4 (rank 3), g6 (rank 5)
    const BB input = (BB{1} << 9) | (BB{1} << 27) | (BB{1} << 46);

    EXPECT_EQ(all_bits_above(input), rank_mask(6) | rank_mask(7));
    EXPECT_EQ(all_bits_below(input), rank_mask(0));
}

TEST(BitBoardTopmostMaskTest, SameRankMultipleBits) {
    const BB input = (BB{1} << 24) | (BB{1} << 31);  // a4 and h4

    EXPECT_EQ(all_bits_above(input), expected_all_bits_above_topmost(input));
    EXPECT_EQ(all_bits_below(input), expected_all_bits_below_bottommost(input));
}
// Reference 180-degree rotation: square sq -> 63 - sq.
BB expected_flip_180(BB bb) {
    BB expected = 0;
    BitLoop(bb){
        Square lsb = BitBoard::lsbsq(bb);
        expected |= lsb.rotation_180().bitboard();
    }
    return expected;
}

TEST(BitBoardFlip180Test, EmptyAndFullBoard) {
    constexpr BB full = ~BB{0};

    EXPECT_EQ(flip_180(BB{0}), BB{0});
    EXPECT_EQ(flip_180(full), full);
}

TEST(BitBoardFlip180Test, SingleBitAllSquares) {
    for (int sq = 0; sq < 64; ++sq) {
        const BB input = BB{1} << sq;
        EXPECT_EQ(flip_180(input), expected_flip_180(input)) << "Failed for sq " << sq;
    }
}

TEST(BitBoardFlip180Test, Corners) {
    EXPECT_EQ(flip_180(BB{1} << 0), BB{1} << 63);   // a1 -> h8
    EXPECT_EQ(flip_180(BB{1} << 7), BB{1} << 56);   // h1 -> a8
    EXPECT_EQ(flip_180(BB{1} << 56), BB{1} << 7);   // a8 -> h1
    EXPECT_EQ(flip_180(BB{1} << 63), BB{1} << 0);   // h8 -> a1
}

TEST(BitBoardFlip180Test, SameRankMultipleBits) {
    const BB input = (BB{1} << 24) | (BB{1} << 31);     // a4 and h4
    const BB expected = (BB{1} << 32) | (BB{1} << 39);  // a5 and h5

    EXPECT_EQ(flip_180(input), expected);
    EXPECT_EQ(flip_180(input), expected_flip_180(input));
}

TEST(BitBoardFlip180Test, EdgeRanksAndFiles) {
    EXPECT_EQ(flip_180(rank_mask(0)), rank_mask(7));
    EXPECT_EQ(flip_180(rank_mask(7)), rank_mask(0));
    EXPECT_EQ(flip_180(file_mask(0)), file_mask(7));
    EXPECT_EQ(flip_180(file_mask(7)), file_mask(0));
}

TEST(BitBoardFlip180Test, MultipleBitsAndInvolution) {
    const BB input = (BB{1} << 9) | (BB{1} << 27) | (BB{1} << 42) | (BB{1} << 61);

    EXPECT_EQ(flip_180(input), expected_flip_180(input));
    EXPECT_EQ(flip_180(flip_180(input)), input);
}