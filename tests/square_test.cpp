#include "bitboard.h"
#include "core/coordinate.h"
#include <gtest/gtest.h>

TEST(idx_test, flip_idx) {
    Square king_white = Square("e1");
    Square king_black = king_white.other_perspective();
    ASSERT_EQ(king_black, Square("e8"));
    ASSERT_EQ(Square("b2").other_perspective(), Square("b7"));
}

TEST(mask_test,file_mask){
    File a = File(File::A);

    ASSERT_EQ(a.bitboard(), masks::left);
    ASSERT_EQ(File(File::H).bitboard(), masks::right);
}