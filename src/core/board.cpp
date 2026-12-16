// Copyright 2025 Filip Agert
#include "core/board.h"
#include "bitboard.h"
#include "coordinate.h"
#include "core/move.h"
#include "core/movegen.h"
#include "notation_interface.h"
#include "piece.h"
#include "utils/exceptions.h"
#include "utils/str.h"
#include <algorithm>
#include <cassert>
#include <iostream>
#include <ranges>
#include <sstream>
#include <stdexcept>
using namespace movegen;

bool Board::is_square_empty(Square square) const { return get_piece_at(square) == Piece::NONE; }

bool Board::is_move_quiet(const Move move) const {
    return is_square_empty(move.to()) && (move.flag() != Move::MOVEFLAG_pawn_ep_capture) && (!move.is_promotion());
}
bool Board::is_move_capture(const Move move) const { return !(is_square_empty(move.to()) && (move.flag() != Move::MOVEFLAG_pawn_ep_capture)); }
void Board::clear_board() {
    for (size_t i = 0; i < 64; i++) {
        this->game_board[i] = Piece::NONE;
    }
    for (size_t p = 0; p < 7; p++)
        piece_bb[p] = 0;
    color_bb[0] = 0;
    color_bb[1] = 0;
}

bool does_move_check(const Move candidate, const uint8_t king_color) {
    throw NotImplemented();
    // Can do a bitboard only implementation. Need to: Remove captured piece. Handle en passant.
    return false;
}

bool Board::operator==(const Board &other) const {
    for (int i = 0; i < 64; i++)
        if (!(game_board[i] == other.game_board[i]))
            return false;
    if (castleinfo != other.castleinfo)
        return false;
    if (turn_color != other.turn_color)
        return false;
    if ((en_passant_square != other.en_passant_square))
        return false;
    if (check != other.check)
        return false;
    if (ply_moves != other.ply_moves)
        return false;
    if (full_moves != other.full_moves)
        return false;
    return true;
}

Board::Board() { clear_board(); }

Board::~Board() {}

void Board::Display_board() {
    const char *files = "A B C D E F G H";

    std::cout << "    " << files << std::endl;
    std::cout << "  +-----------------+" << std::endl;

    for (Rank rank : ALL_RANKS | std::views::reverse) {
        std::cout << rank.as_char() << " | ";
        for (File file : ALL_FILES) {
            Square sq = Square(file, rank);
            Piece p = get_piece_at(sq);
            char printval = p.to_char();
            if (printval == ' ' && is_en_passant() && en_passant_square == sq)
                printval = 'x';
            std::cout << printval << ' ';
        }
        std::cout << "| " << rank.as_char() << "     ";
        switch (rank.rank) {
        case 7: {
            std::cout << "Turn: " << turn_color.to_char();
            break;
        }
        case 6: {
            std::cout << "Ply counter: " << ply_moves;
            break;
        }
        case 5: {
            std::cout << "Move counter: " << full_moves;
            break;
        }
        case 4: {
            std::cout << "En passant: " << is_en_passant();
            break;
        }
            // case 3: {
            //     std::cout << "Castle rights: " << NotationInterface::castling_rights(castling);
            //     break;
            // }
        case 2: {
            std::cout << "Number of white pieces: (not implemented)";
            break;
        }
        case 1: {
            std::cout << "Number of black pieces: (not implemented)";
            break;
        }
        default:
        }
        std::cout << std::endl;
    }

    std::cout << "  +-----------------+" << std::endl;
    std::cout << "    " << files << std::endl;
}
bool Board::read_fen(const std::string &FEN) {
    this->reset();
    int row = 7;
    int col = 0;

    bool success = true;

    // ---------------------

    for (size_t i = 0; i < FEN.size(); ++i) {
        char ch = FEN[i];
        if (ch == '/')
            continue;
        if (ch == ' ') {
            // reached end of board part
            break;
        }

        if (std::isdigit(ch)) {
            int num = ch - '0';
            col += num;
        } else {
            Piece p = Piece::from_character(ch);
            if (!p.is_piece()) {
                success = false;
                break;
            }

            int idx = NotationInterface::idx(row, col);
            if (p.color() == Color::WHITE)
                add_piece<true>(p.type(), Square(idx));
            else
                add_piece<false>(p.type(), Square(idx));

            col++;
        }

        if (col > 7) {
            col = 0;
            row--;
        }
        if (row < 0)
            break;
    }

    // ---------------------------------------
    // 2. Parse remaining FEN fields
    //     side castle enpassant halfmove fullmove
    // ---------------------------------------
    std::istringstream iss(FEN);
    std::string boardPart, turnPart, castlePart, epPart, halfPart, movePart;

    iss >> boardPart >> turnPart >> castlePart >> epPart >> halfPart >> movePart;

    // Side to move
    if (turnPart == "w")
        turn_color = Color::WHITE; // white
    else if (turnPart == "b")
        turn_color = Color::BLACK; // black
    else
        success = false;

    // Castling rights
    castleinfo = 0;
    if (castlePart != "-") {
        for (char c : castlePart) {
            switch (c) {
            case 'K':
                castleinfo |= castling::cast_white_kingside;
                break;
            case 'Q':
                castleinfo |= castling::cast_white_queenside;
                break;
            case 'k':
                castleinfo |= castling::cast_black_kingside;
                break;
            case 'q':
                castleinfo |= castling::cast_black_queenside;
                break;
            default:
                success = false;
            }
        }
    }

    // En passant
    if (epPart == "-") {
        en_passant_square = Square::A1;
    } else {
        en_passant_square = Square(epPart);
        if (en_passant_square.square > 63)
            success = false;
    }

    // Halfmove clock
    std::optional<int> opt_ply = Utils::try_process_int(halfPart);
    if (!opt_ply) {
        throw std::runtime_error("Could not process ply" + FEN);
    }
    ply_moves = opt_ply.value();

    // Fullmove number
    std::optional<int> opt_full = Utils::try_process_int(movePart);
    if (!opt_full) {
        full_moves = 0;
    } else {
        full_moves = opt_full.value();
    }

    // ----------------------------
    // 3. Store results in state
    // ----------------------------

    return success;
}
std::string Board::fen_from_state() const {
    std::string FEN;
    FEN.reserve(92);

    for (Rank rank : ALL_RANKS | std::views::reverse) {
        int emptyCount = 0;

        for (File file : ALL_FILES) {
            Square sq = Square(file, rank);
            Piece piece = get_piece_at(sq);

            if (piece == Piece::NONE) {
                emptyCount++;
            } else {
                if (emptyCount > 0) {
                    FEN += std::to_string(emptyCount);
                    emptyCount = 0;
                }
                FEN += piece.to_char();
            }
        }

        if (emptyCount > 0)
            FEN += std::to_string(emptyCount);

        if (rank != Rank::FIRST)
            FEN += '/';
    }

    FEN += ' ';

    // --------------------------------------------------------
    // 2. Whose turn?
    // --------------------------------------------------------
    FEN += (turn_color == Color::WHITE ? 'w' : 'b');
    FEN += ' ';

    // --------------------------------------------------------
    // 3. Castling rights
    // --------------------------------------------------------
    FEN += NotationInterface::castling_rights(castleinfo);
    FEN += " ";

    // --------------------------------------------------------
    // 4. En passant square
    // --------------------------------------------------------
    if (is_en_passant())
        FEN += en_passant_square.to_string();
    else
        FEN += '-';

    FEN += ' ';

    // --------------------------------------------------------
    // 5. Halfmove (ply) clock
    // --------------------------------------------------------
    FEN += std::to_string(ply_moves);
    FEN += ' ';

    // --------------------------------------------------------
    // 6. Fullmove number
    // --------------------------------------------------------
    FEN += std::to_string(full_moves);

    return FEN;
}
Board::Board(const std::string &fen) { read_fen(fen); }

bool Board::is_move_legal_expensive(const Move move) {
    bool is_white = get_turn_color() == Color::WHITE;
    std::array<Move, 218> arr;
    int n = is_white ? get_moves<full_search, true>(arr, king_checked<true>()) : get_moves<full_search, false>(arr, king_checked<false>());
    auto it = std::find(arr.begin(), arr.begin() + n, move);
    return it != arr.begin() + n;
}
template <bool is_white> bool Board::is_move_legal_assume_pseudolegal(const Move move) {
#ifndef NDEBUG
    BB occ_pre = occupancy<true>();
    BB occ_pre_b = occupancy<false>();
#endif
    auto info = do_move<is_white>(move);
    bool is_king_check = king_checked<is_white, true>();
    undo_move<is_white>(info, move);
    assert(occ_pre == occupancy<true>());
    assert(occ_pre_b == occupancy<false>());
#ifndef NDEBUG
    assert(is_move_pseudolegal<is_white>(move));
    if (!is_move_legal_expensive(move) == (!is_king_check)) {
        (void)is_move_pseudolegal<is_white>(move);
        std::array<Move, 218> arr;
        int n = get_moves<full_search, is_white>(arr, king_checked<is_white>());
        std::string fen = fen_from_state();
        Display_board();
        std::cerr << "Move: " << move.flag() << std::endl;
        for (int i = 0; i < n; ++i) {
            const Move &generated = arr[i];

            if (generated.from() == move.from() && generated.to() == move.to()) {
                std::cerr << "Same squares, different flags? " << int(generated.flag()) << " vs " << int(move.flag()) << '\n';
            }
        }
        assert(false);
    }
#endif
    return !is_king_check;
}

template <bool is_white> bool Board::is_move_pseudolegal(const Move move) {
    Piece piece = get_piece_at(move.from());
    constexpr Color turn_color = is_white ? Color::WHITE : Color::BLACK;
    if (!(piece.color() == turn_color))
        return false;
    Piece target = get_piece_at(move.to());
    if (target.color() == turn_color)
        return false;

    assert(move.is_valid());
    Move::Flag flag = move.flag();
    ASSUME(flag >= 0 && flag <= 12);
    BB target_bb = move.to().bitboard();
    BB source_bb = move.from().bitboard();

    switch (flag) {

    case Move::MOVEFLAG_silent:
        if (piece.type() == PieceType::PAWN) {
            if (move.to().rank() != (get_pawn_promote_rank<is_white>()) && (!is_en_passant() || move.to() != en_passant_square) &&
                std::abs(static_cast<int>(move.to().square) - static_cast<int>(move.from().square)) != 16 &&
                target_bb & pawn_moves<is_white>(source_bb, occupancy<is_white>(), occupancy<!is_white>(), 0))
                return true;
            return false;
        } else if (piece.type() == PieceType::ROOK) {
            constexpr Square friendly_longsq = is_white ? Square::A1 : Square::A8;
            constexpr Square friendly_shortsq = is_white ? Square::H1 : Square::H8;
            if ((move.from() == friendly_longsq) || (move.from() == friendly_shortsq))
                return false;
        } else if (piece.type() == PieceType::KING) {
            Square kingstart = get_castle_from_sq<is_white, PieceType::KING, Move::MOVEFLAG_short_castling>();
            if (kingstart == move.from())
                return false;
        }

        if (target_bb & movegen::get_atk_bb<is_white>(move.from(), occupancy(), piece.type()))
            return true;

        break;
    case Move::MOVEFLAG_pawn_double_push:
        if (piece.type() == PieceType::PAWN && move.from().rank() == get_pawn_pre_promote_rank<!is_white>() &&
            (target_bb & movegen::pawn_forward_moves<is_white>(source_bb, occupancy()))) {
            return true;
        }
        break;
    case Move::MOVEFLAG_pawn_ep_capture:
        if (piece.type() == PieceType::PAWN && is_en_passant() &&
            (target_bb & movegen::pawn_attack_moves<is_white>(source_bb, 0, en_passant_square.bitboard())))
            return true;
        break;
    case Move::MOVEFLAG_promote_queen:
        [[fallthrough]];
    case Move::MOVEFLAG_promote_bishop:
        [[fallthrough]];
    case Move::MOVEFLAG_promote_knight:
        [[fallthrough]];
    case Move::MOVEFLAG_promote_rook:
        if (piece.type() == PieceType::PAWN && move.from().rank() == get_pawn_pre_promote_rank<is_white>() &&
            // check it actually can go there...
            (target_bb & movegen::pawn_moves<is_white>(source_bb, occupancy<is_white>(), occupancy<!is_white>(), 0))) {
            return true;
        }
        break;
    case Move::MOVEFLAG_long_castling:
        [[fallthrough]];
    case Move::MOVEFLAG_short_castling:
        if (piece.type() == PieceType::KING &&
            (target_bb & movegen::king_castle_moves(source_bb, occupancy(), get_atk_bb<!is_white, false>(), castleinfo, turn_color))) {
            return true;
        }
        break;
    case Move::MOVEFLAG_remove_all_castle:
        if (piece.type() == PieceType::KING && (target_bb & movegen::king_atk(move.from()))) {
            return true;
        }
        break;
    case Move::MOVEFLAG_remove_short_castle:
        [[fallthrough]];
    case Move::MOVEFLAG_remove_long_castle:
        if (piece.type() == PieceType::ROOK && (target_bb & movegen::rook_atk(move.from(), occupancy()))) {
            return true;
        }
        break;
    case Move::MOVEFLAG_null_move:
        assert(false && "Should not be here");
        break;
    default:
        __builtin_unreachable();
    }
    return false;
}

template bool Board::is_move_pseudolegal<true>(const Move);
template bool Board::is_move_pseudolegal<false>(const Move);
template bool Board::is_move_legal_assume_pseudolegal<true>(const Move);
template bool Board::is_move_legal_assume_pseudolegal<false>(const Move);
