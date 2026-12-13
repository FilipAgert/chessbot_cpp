
#include "core/board.h"
#include "core/integer_representation.h"
#include "core/move.h"
#include "core/notation_interface.h"
#include "core/zobrist.h"
#include "search/TT.h"
#include "utils/config.h"
#include <gtest/gtest.h>
#include <memory>

// TEST(ZobroistTest, rand) {
//     int numhi = 0;
//     int numtest = 10000;
//     const ZobroistHasher &hasher = ZobroistHasher::instance();
//     for (int i = 0; i < numtest; i++) {
//         uint64_t number = hasher.rand_uint64_t();
//         numhi += BitBoard::bitcount(number);
//     }

//     int avg = numtest * 32;
//     float stdev = sqrt(64 * numtest * 0.5 * 0.5);
//     float nstdev = abs(numhi - avg) / stdev;

//     float expected = 3;
//     ASSERT_LE(nstdev, expected);
// }
TEST(ZobroistTest, test_hash_nbr_grt0) {
    const ZobroistHasher &hasher = ZobroistHasher::instance();
    ASSERT_GT(hasher.black_number, 0);

    for (std::array<uint64_t, 64> arr : hasher.piece_numbers) {
        for (uint64_t n : arr) {
            ASSERT_GT(n, 0);
        }
    }
    for (uint64_t n : hasher.castle_numbers) {
        ASSERT_GT(n, 0);
    }
    for (uint64_t n : hasher.ep_numbers) {
        ASSERT_GT(n, 0);
    }
}

TEST(ZobroistTest, hashState) {
    const ZobroistHasher &hasher = ZobroistHasher::instance();
    Board state;
    state.read_fen(NotationInterface::starting_FEN());
    uint64_t hash = hasher.hash_board(state);
    ASSERT_GT(hash, 0);
    int bitcount = BitBoard::bitcount(hash);

    ASSERT_GT(bitcount, 15);
    ASSERT_LT(bitcount, 64 - 15);
}

TEST(ZobroistTest, nullMoveHashDelta) {
    const ZobroistHasher &hasher = ZobroistHasher::instance();
    Board board;
    board.read_fen(NotationInterface::starting_FEN());

    uint64_t before = hasher.hash_board(board);
    Move null_move(0, 0, moveflag::MOVEFLAG_null_move);
    auto info = board.do_move<true, moveflag::MOVEFLAG_null_move>(null_move);

    uint64_t after = hasher.hash_board(board);
    EXPECT_EQ(after, before ^ hasher.delta(info.delta));

    board.undo_move<true>(info, null_move);
    EXPECT_EQ(before, hasher.hash_board(board));
}
TEST(ZobroistTest, multiMoveIncrementalHashDelta) {
    const ZobroistHasher &hasher = ZobroistHasher::instance();
    Board board;
    board.read_fen(NotationInterface::starting_FEN());

    const uint64_t initial_hash = hasher.hash_board(board);
    uint64_t incremental_hash = initial_hash;

    // 5 moves covering:
    // 1. White double pawn push (sets en passant target square)
    // 2. Black double pawn push (replaces en passant target square)
    // 3. White knight move (clears en passant, standard piece move)
    // 4. Black knight move (standard piece move)
    // 5. White king move (revokes White castling rights)
    const std::array<Move, 5> moves = {{
        Move(NotationInterface::idx_from_string("e2"), NotationInterface::idx_from_string("e4"), moveflag::MOVEFLAG_pawn_double_push),
        Move(NotationInterface::idx_from_string("c7"), NotationInterface::idx_from_string("c5"), moveflag::MOVEFLAG_pawn_double_push),
        Move(NotationInterface::idx_from_string("g1"), NotationInterface::idx_from_string("f3"), moveflag::MOVEFLAG_silent),
        Move(NotationInterface::idx_from_string("b8"), NotationInterface::idx_from_string("c6"), moveflag::MOVEFLAG_silent),
        Move(NotationInterface::idx_from_string("e1"), NotationInterface::idx_from_string("e2"), moveflag::MOVEFLAG_silent),
    }};

    std::vector<RestoreMoveInfo> history;
    std::vector<uint64_t> expected_hashes = {initial_hash};

    // Forward pass: apply 5 moves and verify incremental delta hash matches full hash_board()
    for (size_t ply = 0; ply < moves.size(); ++ply) {
        const Move m = moves[ply];
        const bool is_white = (ply % 2 == 0);

        RestoreMoveInfo info = is_white ? board.do_move<true>(m) : board.do_move<false>(m);
        uint64_t delta = is_white ? hasher.delta(info.delta) : hasher.delta(info.delta);

        incremental_hash ^= delta;
        uint64_t full_hash = hasher.hash_board(board);

        EXPECT_EQ(incremental_hash, full_hash) << "Hash mismatch after move at ply " << ply;

        history.push_back(info);
        expected_hashes.push_back(full_hash);
    }

    // Backward pass: undo all 5 moves in reverse and verify hashes restore cleanly
    for (int ply = static_cast<int>(moves.size()) - 1; ply >= 0; --ply) {
        const Move m = moves[ply];
        const bool is_white = (ply % 2 == 0);

        if (is_white) {
            board.undo_move<true>(history[ply], m);
        } else {
            board.undo_move<false>(history[ply], m);
        }

        uint64_t restored_hash = hasher.hash_board(board);
        EXPECT_EQ(restored_hash, expected_hashes[ply]) << "Hash mismatch after undoing ply " << ply;
    }

    EXPECT_EQ(hasher.hash_board(board), initial_hash);
}

TEST(TransTest, optionalReturn) {
    const ZobroistHasher &hasher = ZobroistHasher::instance();
    Board state;
    state.read_fen(NotationInterface::starting_FEN());
    uint64_t hash = hasher.hash_board(state);
    std::unique_ptr<TranspositionTable> tab = std::make_unique<TranspositionTable>(TT_SIZE_MB);
    ASSERT_FALSE(tab->get(hash));
    tab->store(hash, Move{2, 9}, 0, SearchNodeType::exact, 0);
    ASSERT_TRUE(tab->get(hash));
}
TEST(TransTest, preservesMoveFromAlwaysReplaceSlot) {
    TranspositionTable tab(4);
    constexpr uint64_t hash_a = 0x8000000000000000ULL;
    constexpr uint64_t hash_b = 0x4000000000000000ULL;
    const Move saved_move{1, 2};

    tab.store(hash_a, saved_move, 0, SearchNodeType::exact, 1);
    tab.store(hash_b, Move{2, 3}, 0, SearchNodeType::exact, 10);
    tab.store(hash_a, Move{}, 0, SearchNodeType::exact, 11);

    const auto entry = tab.get(hash_a);
    ASSERT_TRUE(entry);
    EXPECT_EQ(entry->bestmove.source, saved_move.source);
    EXPECT_EQ(entry->bestmove.target, saved_move.target);
}
TEST(TransTest, pvStartsWithSelectedMoveAndRestoresPosition) {
    TranspositionTable tab(4);
    Board board;
    ASSERT_TRUE(board.read_fen(NotationInterface::starting_FEN()));
    StateStack stack;
    const ZobroistHasher &hasher = ZobroistHasher::instance();
    const uint64_t root_hash = hasher.hash_board(board);
    const Move bestmove{"e2e4"};

    const std::vector<Move> pv = tab.get_pv(board, bestmove, 1, stack);

    ASSERT_EQ(pv.size(), 1);
    EXPECT_EQ(pv[0].source, bestmove.source);
    EXPECT_EQ(pv[0].target, bestmove.target);
    EXPECT_EQ(hasher.hash_board(board), root_hash);
    EXPECT_EQ(stack.len(), 0);
}
TEST(ZobroistTest, TranspositionIdentity) {
    // We will establish the position after 1. e4 e5 2. Nf3 Nc6 3. Nc3 Nf6

    // --- SETUP: Standard Move Order (A) ---
    Board board_A;
    board_A.read_fen(NotationInterface::starting_FEN());

    // Define moves using internal representation (e.g., from square, to square)
    // NOTE: You must replace the integer pairs with the correct representation
    //       used by your 'Move' constructor (e.g., (E2, E4) or a move object)

    // Example using placeholder squares (assuming 0-63 indices):
    // E2=12, E4=28, E7=52, E5=36, G1=6, F3=21, B8=57, C6=42, B1=1, C3=18, G8=62, F6=45

    std::vector<Move> moves_A = {
        Move{12, 28}, // 1. e4
        Move{52, 36}, // 1... e5
        Move{6, 21},  // 2. Nf3
        Move{57, 42}, // 2... Nc6
        Move{1, 18},  // 3. Nc3
        Move{62, 45}  // 3... Nf6
    };

    board_A.do_move<false>(moves_A[0]); // 1. e4
    board_A.do_move<true>(moves_A[1]);  // 1... e5
    board_A.do_move<false>(moves_A[2]); // 2. Nf3
    board_A.do_move<true>(moves_A[3]);  // 2... Nc6
    board_A.do_move<false>(moves_A[4]); // 3. Nc3
    board_A.do_move<true>(moves_A[5]);  // 3... Nf6

    const ZobroistHasher &hasher = ZobroistHasher::instance();
    uint64_t hash_A = hasher.hash_board(board_A);

    // --- SETUP: Swapped Move Order (B) ---
    Board board_B;
    board_B.read_fen(NotationInterface::starting_FEN());

    std::vector<Move> moves_B = {
        Move{12, 28}, // 1. e4
        Move{52, 36}, // 1... e5
        Move{1, 18},  // 2. Nc3  <-- Swapped
        Move{62, 45}, // 2... Nf6 <-- Swapped
        Move{6, 21},  // 3. Nf3
        Move{57, 42}  // 3... Nc6
    };

    // Apply moves_B with alternating template parameter: false, true, false, true, false, true
    board_B.do_move<false>(moves_B[0]); // 1. e4
    board_B.do_move<true>(moves_B[1]);  // 1... e5
    board_B.do_move<false>(moves_B[2]); // 2. Nc3
    board_B.do_move<true>(moves_B[3]);  // 2... Nf6
    board_B.do_move<false>(moves_B[4]); // 3. Nf3
    board_B.do_move<true>(moves_B[5]);  // 3... Nc6
    uint64_t hash_B = hasher.hash_board(board_B);

    // --- ASSERTION ---
    // The final positions are identical, so their Zobrist hashes must be identical.
    ASSERT_EQ(hash_A, hash_B) << "Zobrist hash failed: Hashes for the same position are different!";

    // Optional: Print final FENs to visually confirm they are identical
    // std::cout << "FEN A: " << board_A.to_fen() << std::endl;
    // std::cout << "FEN B: " << board_B.to_fen() << std::endl;
}
TEST(ZobristTest, TranspositionIdentity) {
    // Target position: Four Knights Game after 3... Nf6

    // --- SETUP: Standard Move Order (A) ---
    Board board_A;
    board_A.read_fen(NotationInterface::starting_FEN());

    // 1. e4 e5 2. Nf3 Nc6 3. Nc3 Nf6
    std::vector<std::string> moves_A = {"e2e4", "e7e5", "g1f3", "b8c6", "b1c3", "g8f6"};
    Move m;

    // Apply moves_A with alternating template parameter: true, false, true, false, true, false
    m = Move(moves_A[0]);
    board_A.do_move<true>(m); // 1. e4 (White)
    m = Move(moves_A[1]);
    board_A.do_move<false>(m); // 1... e5 (Black)
    m = Move(moves_A[2]);
    board_A.do_move<true>(m); // 2. Nf3 (White)
    m = Move(moves_A[3]);
    board_A.do_move<false>(m); // 2... Nc6 (Black)
    m = Move(moves_A[4]);
    board_A.do_move<true>(m); // 3. Nc3 (White)
    m = Move(moves_A[5]);
    board_A.do_move<false>(m); // 3... Nf6 (Black)

    const ZobroistHasher &hasher = ZobroistHasher::instance();
    uint64_t hash_A = hasher.hash_board(board_A);

    // --- SETUP: Swapped Move Order (B) ---
    Board board_B;
    board_B.read_fen(NotationInterface::starting_FEN());

    // 1. e4 e5 2. Nc3 Nf6 3. Nf3 Nc6
    std::vector<std::string> moves_B = {"e2e4", "e7e5", "b1c3", "g8f6", "g1f3", "b8c6"};

    // Apply moves_B with alternating template parameter: true, false, true, false, true, false
    m = Move(moves_B[0]);
    board_B.do_move<true>(m); // 1. e4 (White)
    m = Move(moves_B[1]);
    board_B.do_move<false>(m); // 1... e5 (Black)
    m = Move(moves_B[2]);
    board_B.do_move<true>(m); // 2. Nc3 (White)
    m = Move(moves_B[3]);
    board_B.do_move<false>(m); // 2... Nf6 (Black)
    m = Move(moves_B[4]);
    board_B.do_move<true>(m); // 3. Nf3 (White)
    m = Move(moves_B[5]);
    board_B.do_move<false>(m); // 3... Nc6 (Black)

    uint64_t hash_B = hasher.hash_board(board_B);

    // ASSERTION: The hashes MUST be the same
    ASSERT_EQ(hash_A, hash_B) << "Transposition failed: Identical positions have different hashes.";

    // Optional check: Ensure the final FENs are identical.
    // ASSERT_EQ(board_A.to_fen(), board_B.to_fen());
}
TEST(ZobristTest, MoveUndoIntegrity) {
    Board board;
    board.read_fen(NotationInterface::starting_FEN());

    const ZobroistHasher &hasher = ZobroistHasher::instance();
    uint64_t hash_A = hasher.hash_board(board);

    std::string move_uci_string = "d2d4";

    // Create and perform the move
    Move move_object = Move(move_uci_string);
    auto info = board.do_move<true>(move_object);
    uint64_t hash_B = hasher.hash_board(board);

    ASSERT_NE(hash_A, hash_B) << "Hash did not change after move " << move_uci_string;

    // Undo the move
    board.undo_move<true>(info, move_object);
    uint64_t hash_C = hasher.hash_board(board);

    // ASSERTION 2: Hash must return to the original value
    ASSERT_EQ(hash_A, hash_C) << "Hash failed to revert after undo_move.";
}
