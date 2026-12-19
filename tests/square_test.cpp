#include "core/coordinate.h"
#include <gtest/gtest.h>

TEST(idx_test, flip_idx) {
    Square king_white = Square("e1");
    Square king_black = king_white.other_perspective();
    ASSERT_EQ(king_black, Square("e8"));
    ASSERT_EQ(Square("b2").other_perspective(), Square("b7"));
}