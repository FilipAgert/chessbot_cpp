// board_test.cpp
#include "eval/interior_node_detection.h"
#include <gtest/gtest.h>
#include <string>

TEST(interior_node, pawn_blockage){
    std::string fen = "4k3/8/3pPp2/1p1P1P1p/1P5P/5P2/3K4/8 w - -";
    Board board(fen);

    bool blocked = Eval::blockage(board);

    ASSERT_TRUE(blocked);
}