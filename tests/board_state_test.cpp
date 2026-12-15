// board_test.cpp
#include "color.h"
#include "core/board.h"
#include "core/move.h"
#include "core/notation_interface.h"
#include "piece.h"
#include <gtest/gtest.h>
#include <string>

TEST(BoardTest, doUndoMove) {
    Board board;
    std::string starting_fen = NotationInterface::starting_FEN();
    board.read_fen(starting_fen);

    Move move;
    move.source = NotationInterface::idx_from_string("a2");
    move.target = NotationInterface::idx_from_string("a4");
    ASSERT_EQ(board.get_turn_color(), Color::WHITE);
    RestoreMoveInfo info = board.do_move_no_flag<true>(move);
    ASSERT_TRUE(board.is_square_empty(move.source));
    ASSERT_FALSE(board.is_square_empty(move.target));
    Piece p = Piece::WHITE_PAWN;
    ASSERT_EQ(board.get_piece_at(move.target), p);
    ASSERT_EQ(board.get_turn_color(), Color::BLACK);
    board.undo_move<true>(info, move);
    ASSERT_FALSE(board.is_square_empty(move.source));
    ASSERT_TRUE(board.is_square_empty(move.target));
    ASSERT_EQ(board.get_turn_color(), Color::WHITE);
}

TEST(BoardTest, doUndoMovePromotion) {
    Board board;
    // White pawn on a7 ready to promote
    std::string fen = "8/P7/8/8/8/8/8/8 w - - 0 1";
    board.read_fen(fen);

    Move move = Move(NotationInterface::idx_from_string("a7"), NotationInterface::idx_from_string("a8"), PieceType(PieceType::QUEEN));

    ASSERT_EQ(move.flag, moveflag::MOVEFLAG_promote_queen);

    RestoreMoveInfo info = board.do_move_no_flag<true>(move);

    ASSERT_TRUE(board.is_square_empty(move.source));
    ASSERT_EQ(board.get_piece_at(move.target), Piece::WHITE_QUEEN);
    ASSERT_EQ(board.get_turn_color(), Color::BLACK);

    board.undo_move<true>(info, move);

    ASSERT_FALSE(board.is_square_empty(move.source));
    ASSERT_TRUE(board.is_square_empty(move.target));
    ASSERT_EQ(board.get_piece_at(move.source), Piece::WHITE_PAWN);
    ASSERT_EQ(board.get_turn_color(), Color::WHITE);
}
TEST(BoardTest, doUndoMoveCapture) {
    Board original;
    Board modified;
    // White pawn on e4, black pawn on d5 so exd5 is legal
    std::string fen = "8/8/8/3p4/4P3/8/8/8 w - - 0 1";
    modified.read_fen(fen);
    original.read_fen(fen);

    Move move;
    move.source = NotationInterface::idx_from_string("e4");
    move.target = NotationInterface::idx_from_string("d5");

    Piece captured = modified.get_piece_at(move.target);
    RestoreMoveInfo info = modified.do_move_no_flag<true>(move);

    ASSERT_EQ(modified.get_piece_at(move.target), Piece::WHITE_PAWN);
    ASSERT_TRUE(modified.is_square_empty(move.source));
    ASSERT_EQ(modified.get_turn_color(), Color::BLACK);
    ASSERT_FALSE(modified.get_en_passant());

    modified.undo_move<true>(info, move);
    ASSERT_FALSE(modified.get_en_passant());

    ASSERT_EQ(modified.get_piece_at(move.source), Piece::WHITE_PAWN);
    ASSERT_EQ(modified.get_piece_at(move.target), captured);
    ASSERT_EQ(modified.get_turn_color(), Color::WHITE);
    ASSERT_EQ((int)modified.get_num_pieces(), (int)original.get_num_pieces());
    ASSERT_EQ(modified.get_en_passant(), original.get_en_passant());
    ASSERT_EQ(modified.get_en_passant_square(), original.get_en_passant_square());
    ASSERT_EQ(modified, original);
}
TEST(BoardTest, do_move_move_ctr) {
    Board modified;

    // Position engineered so white can capture and later promote
    std::string fen = "8/4p1k1/8/3P4/8/8/8/5K2 b - - 0 1";

    modified.read_fen(fen);
    Move m1;

    m1 = Move("e7e5");
    RestoreMoveInfo info1 = modified.do_move_no_flag<false>(m1);
    ASSERT_EQ(modified.get_full_moves(), 2);
    modified.undo_move<false>(info1, m1);
    ASSERT_EQ(modified.get_full_moves(), 1);
}
TEST(BoardTest, doUndoMoveEnPassant) {
    Board original;
    Board modified;

    // Position engineered so white can capture and later promote
    std::string fen = "8/4p1k1/8/3P4/8/8/8/5K2 b - - 0 1";

    original.read_fen(fen);
    modified.read_fen(fen);

    Move m1, m2;

    m1 = Move("e7e5");
    m2 = Move("d5e6");
    m1.flag = moveflag::MOVEFLAG_pawn_double_push;
    m2.flag = moveflag::MOVEFLAG_pawn_ep_capture;
    RestoreMoveInfo info1 = modified.do_move<false>(m1);
    RestoreMoveInfo info2 = modified.do_move<true>(m2);
    ASSERT_EQ(modified.get_num_pieces(), 3);
    modified.undo_move<true>(info2, m2);
    modified.undo_move<false>(info1, m1);
    ASSERT_EQ(modified.get_turn_color(), original.get_turn_color());
    ASSERT_EQ(modified.get_castling(), original.get_castling());
    ASSERT_EQ(modified.get_num_pieces(), 4);
    ASSERT_EQ(modified.get_en_passant(), original.get_en_passant());
    ASSERT_EQ(modified.get_castling(), original.get_castling());
    ASSERT_EQ(modified, original);
}
TEST(BoardTest, doUndoMoveEnPassantFEN) {
    Board board;
    // White pawn on e5, black pawn on d7 ready for d5 enabling e.p.
    std::string fen = "8/8/8/3pP3/8/8/8/8 w - d6 0 1";
    board.read_fen(fen);
    Move ep_move;
    ep_move.source = NotationInterface::idx_from_string("e5");
    ep_move.target = NotationInterface::idx_from_string("d6");
    ep_move.flag = moveflag::MOVEFLAG_pawn_ep_capture;

    RestoreMoveInfo info = board.do_move<true>(ep_move);

    ASSERT_TRUE(board.is_square_empty(NotationInterface::idx_from_string("e5")));
    ASSERT_EQ(board.get_piece_at(NotationInterface::idx_from_string("d6")), Piece::WHITE_PAWN);
    ASSERT_TRUE(board.is_square_empty(NotationInterface::idx_from_string("d5")));
    ASSERT_EQ(board.get_turn_color(), Color::BLACK);

    board.undo_move<true>(info, ep_move);

    ASSERT_FALSE(board.is_square_empty(NotationInterface::idx_from_string("e5")));
    ASSERT_EQ(board.get_piece_at(NotationInterface::idx_from_string("d5")), Piece::BLACK_PAWN);
    ASSERT_TRUE(board.is_square_empty(NotationInterface::idx_from_string("d6")));
    ASSERT_EQ(board.get_turn_color(), Color::WHITE);
}
TEST(BoardTest, chainedMovesUndoEquality) {
    Board original;
    Board modified;

    std::string fen = NotationInterface::starting_FEN();
    original.read_fen(fen);
    modified.read_fen(fen);

    // Moves: 1. e2e4, 1... e7e5, 2. g1f3
    Move m1, m2, m3;

    m1.source = NotationInterface::idx_from_string("e2");
    m1.target = NotationInterface::idx_from_string("e4");

    m2.source = NotationInterface::idx_from_string("e7");
    m2.target = NotationInterface::idx_from_string("e5");

    m3.source = NotationInterface::idx_from_string("g1");
    m3.target = NotationInterface::idx_from_string("f3");

    auto info1 = modified.do_move_no_flag<true>(m1);
    auto info2 = modified.do_move_no_flag<false>(m2);
    auto info3 = modified.do_move_no_flag<true>(m3);

    // Now undo in reverse order
    modified.undo_move<true>(info3, m3);
    modified.undo_move<false>(info2, m2);
    modified.undo_move<true>(info1, m1);

    ASSERT_TRUE(modified == original);
}
TEST(BoardTest, chainedMoveCapture) {
    Board original;
    Board modified;

    // Position engineered so white can capture and later promote
    std::string fen = "8/4p1k1/8/3P4/8/8/8/5K2 b - - 0 1";

    original.read_fen(fen);
    modified.read_fen(fen);

    Move m1, m2;

    m1 = Move("e7e6");
    m2 = Move("d5e6");
    auto info1 = modified.do_move_no_flag<false>(m1);
    auto info2 = modified.do_move_no_flag<true>(m2);

    // Undo moves in reverse
    modified.undo_move<true>(info2, m2);
    modified.undo_move<false>(info1, m1);

    // Should match the  exactly
    ASSERT_TRUE(modified == original);
}
TEST(BoardTest, chainedMovesCapturePromotionUndoEquality) {
    Board original;
    Board modified;

    // Position engineered so white can capture and later promote
    std::string fen = "8/4p1k1/8/3P4/8/8/8/5K2 b - - 0 1";

    original.read_fen(fen);
    modified.read_fen(fen);

    Move m1, m2, m3, m4, m5, m6;

    m1 = Move("e7e5");
    m1.flag = moveflag::MOVEFLAG_pawn_double_push;
    m2 = Move("d5e6");
    m2.flag = moveflag::MOVEFLAG_pawn_ep_capture;
    m3 = Move("g7f6");
    m4 = Move("e6e7");
    m5 = Move("f6f7");
    m6 = Move("e7e8Q");
    m6.flag = moveflag::MOVEFLAG_promote_queen;

    auto info1 = modified.do_move<false>(m1);
    auto info2 = modified.do_move<true>(m2);
    auto info3 = modified.do_move<false>(m3);
    auto info4 = modified.do_move<true>(m4);
    auto info5 = modified.do_move<false>(m5);
    auto info6 = modified.do_move<true>(m6);

    modified.undo_move<true>(info6, m6);
    modified.undo_move<false>(info5, m5);
    modified.undo_move<true>(info4, m4);
    modified.undo_move<false>(info3, m3);
    modified.undo_move<true>(info2, m2);
    modified.undo_move<false>(info1, m1);

    // Should match the  exactly
    if (modified != original) {
        modified.Display_board();
        original.Display_board();
    }
    ASSERT_TRUE(modified == original);
}

TEST(BoardTest, enPassantSquare) {
    Board board;
    std::string starting_fen = NotationInterface::starting_FEN();
    board.read_fen(starting_fen);

    Move move;
    move.source = NotationInterface::idx_from_string("a2");
    move.target = NotationInterface::idx_from_string("a4");
    (void)board.do_move_no_flag<true>(move);
    ASSERT_EQ(board.get_en_passant_square(), NotationInterface::idx_from_string("a3"));
    ASSERT_TRUE(board.get_en_passant());

    move.source = NotationInterface::idx_from_string("a7");
    move.target = NotationInterface::idx_from_string("a5");
    (void)board.do_move_no_flag<false>(move);
    ASSERT_TRUE(board.get_en_passant());
    ASSERT_EQ(board.get_en_passant_square(), NotationInterface::idx_from_string("a6"));

    move = Move("b2b3");
    (void)board.do_move_no_flag<true>(move);
    ASSERT_FALSE(board.get_en_passant());
}
