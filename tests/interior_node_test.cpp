// board_test.cpp
#include "eval/interior_node_detection.h"
#include <gtest/gtest.h>
#include <string>

void blockage_test(std::string fen, bool is_white, bool blocked){
    Board board(fen);
    bool is_blocked = Eval::blockage(board, is_white);
    if (blocked)
        ASSERT_TRUE(is_blocked);
    else
        ASSERT_FALSE(is_blocked);
}
TEST(interior_node, pawn_blockage_1){
    std::string fen = "4k3/8/3pPp2/1p1P1P1p/1P5P/5P2/3K4/8 w - - 0 1";
    Board board(fen);

    bool blocked = Eval::blockage(board, true);
    ASSERT_TRUE(blocked);
    blocked = Eval::blockage(board, false);
    ASSERT_TRUE(blocked);
}
TEST(interior_node, pawn_blockage_kings_same_side){
    std::string fen = "8/8/3pPp2/1p1P1P1p/1P5P/5P2/k2K4/8 w - - 0 1";
    Board board(fen);

    bool blocked = Eval::blockage(board, true);
    ASSERT_FALSE(blocked);
    blocked = Eval::blockage(board, false);
    ASSERT_FALSE(blocked);
}

TEST(interior_node, pawn_blockage_2){
    std::string fen = "4k3/8/3p1p2/1p1P1P1p/1P5P/5P2/3K4/8 w - - 0 1";
    Board board(fen);

    bool blocked = Eval::blockage(board, true);
    ASSERT_TRUE(blocked);
    blocked = Eval::blockage(board, false);
    ASSERT_TRUE(blocked);
}
TEST(interior_node, pawn_blockage_2_same_side){
    std::string fen = "8/8/3p1p2/1p1P1P1p/1P5P/5P2/3K2k1/8 w - - 0 1";
    Board board(fen);

    bool blocked = Eval::blockage(board, true);

    ASSERT_FALSE(blocked);
    
    blocked = Eval::blockage(board, false);

    ASSERT_FALSE(blocked);
}
TEST(interior_node, pawn_blockage_3){
    std::string fen = "4k3/8/3p4/1p1P1P1p/1P5P/5P2/3K4/8 w - - 0 1";
    Board board(fen);

    bool blocked = Eval::blockage(board, true);
    ASSERT_FALSE(blocked);
    blocked = Eval::blockage(board, false);
    ASSERT_FALSE(blocked);
}

TEST(interior_node, pawn_blockage_4){
    std::string fen = "4k3/8/3pPp2/1p1P1P1p/1P6/5P2/3K4/8 w - - 0 1";
    Board board(fen);

    bool blocked = Eval::blockage(board, true);

    ASSERT_FALSE(blocked);
    blocked = Eval::blockage(board, false);

    ASSERT_FALSE(blocked);
}

TEST(interior_node, can_break_block_white){
    blockage_test("4k3/8/3p1p2/1p1P1P1p/1P5P/6P1/3K4/8 w - - 0 1",true,false);

    // white can choose not to push the pawn.
    blockage_test("4k3/8/3p1p2/1p1P1P1p/1P5P/6P1/3K4/8 w - - 0 1",false,true);
}

TEST(interior_node, can_break_block_black){
    blockage_test("4k3/6p1/3p1p2/1p1P1P1p/1P5P/8/3K4/8 w - - 0 1",false,false);

    // black can choose not to push the pawn.
    blockage_test("4k3/6p1/3p1p2/1p1P1P1p/1P5P/8/3K4/8 w - - 0 1",true,true);
}

TEST(interior_node, can_capture_but_blocked){
    blockage_test("4k3/8/4p1p1/1p1pP1P1/1P1P4/1p6/1P1K4/8 w - - 0 1", true, true);
    blockage_test("4k3/8/3pp1p1/2pPP1P1/2P5/1p6/1P1K4/8 w - - 0 1", true, false);
    blockage_test("4k3/8/3pp1p1/2pPP1P1/2P5/1p6/1P1K4/8 w - - 0 1", false, false);
}

TEST(interior_node, not_blocked_no_ram){
    blockage_test("4k3/8/3pp1p1/p1pPP1P1/2P5/8/3K4/8 w - - 0 1", true, false);
}
TEST(interior_node, blocked_because_protected){
    blockage_test("4k3/8/3p1p1p/p1pP1P1P/P1Pp4/3P4/3K4/8 w - - 0 1", true, true);
}
TEST(interior_node, can_eventually_push){
    // white king can capture, then the white pawn can push up.
    blockage_test("4k3/8/3p2p1/p1pP2P1/P1P2p2/5P2/3K4/8 w - - 0 1", true, false);
    blockage_test("4k3/8/3p2p1/p1pP2P1/P1P2p2/5P2/3K4/8 w - - 0 1", false,true);
}
TEST(interior_node, fence_but_can_capture){
    blockage_test("4k3/8/3pp1p1/p1pPP1P1/P1P5/8/3K4/8 w - - 0 1", true, false);
}