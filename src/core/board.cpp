// Copyright 2025 Filip Agert
#include "core/board.h"
#include "bitboard.h"
#include "core/move.h"
#include "core/movegen.h"
#include "notation_interface.h"
#include "utils/exceptions.h"
#include "utils/str.h"
#include <algorithm>
#include <cassert>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace movegen;
using namespace pieces;

bool Board::is_square_empty(uint8_t square) const { return this->get_piece_at(square) == none_piece; }

uint8_t Board::get_square_color(uint8_t square) const { return this->get_piece_at(square).get_color(); }
bool Board::is_move_quiet(const Move move) const {
    return is_square_empty(move.target) && (move.flag != moveflag::MOVEFLAG_pawn_ep_capture) && (!moveflag::is_promotion(move.flag));
}
bool Board::is_move_capture(const Move move) const { return !(is_square_empty(move.target) && (move.flag != moveflag::MOVEFLAG_pawn_ep_capture)); }
void Board::clear_board() {
    for (size_t i = 0; i < 64; i++) {
        this->game_board[i] = Piece();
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
using namespace pieces;

void Board::Display_board() {
    const char *files = "A B C D E F G H";

    std::cout << "    " << files << std::endl;
    std::cout << "  +-----------------+" << std::endl;
    uint8_t ep_sq = err_val8;
    if (en_passant_square)
        ep_sq = en_passant_square;

    for (int r = 7; r >= 0; --r) {
        std::cout << r + 1 << " | ";
        for (int c = 0; c < 8; ++c) {
            uint8_t idx = NotationInterface::idx(r, c);
            Piece p = get_piece_at(idx);
            char printval = p.get_char();
            if (printval == ' ' && ep_sq && ep_sq == idx)
                printval = 'x';
            std::cout << printval << ' ';
        }
        std::cout << "| " << r + 1 << "     ";
        switch (r) {
        case 7: {
            std::cout << "Turn: " << Piece::char_from_val(turn_color);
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
            std::cout << "En passant: " << (en_passant_square > 0);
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
            Piece p = Piece(ch);
            if (!Piece::is_valid_piece(p)) {
                success = false;
                break;
            }

            int idx = NotationInterface::idx(row, col);
            if (p.get_color() == pieces::white)
                add_piece<true>(p.get_type(), idx);
            else
                add_piece<false>(p.get_type(), idx);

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
        turn_color = white; // white
    else if (turnPart == "b")
        turn_color = black; // black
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
        en_passant_square = 0;
    } else {
        en_passant_square = NotationInterface::idx_from_string(epPart);
        if (en_passant_square > 63)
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

    for (int row = 7; row >= 0; row--) {
        int emptyCount = 0;

        for (int col = 0; col <= 7; col++) {
            uint8_t idx = NotationInterface::idx(row, col);
            Piece piece = get_piece_at(idx);

            if (piece == none_piece) {
                emptyCount++;
            } else {
                if (emptyCount > 0) {
                    FEN += std::to_string(emptyCount);
                    emptyCount = 0;
                }
                FEN += piece.get_char();
            }
        }

        if (emptyCount > 0)
            FEN += std::to_string(emptyCount);

        if (row != 0)
            FEN += '/';
    }

    FEN += ' ';

    // --------------------------------------------------------
    // 2. Whose turn?
    // --------------------------------------------------------
    FEN += (turn_color == white ? 'w' : 'b');
    FEN += ' ';

    // --------------------------------------------------------
    // 3. Castling rights
    // --------------------------------------------------------
    FEN += NotationInterface::castling_rights(castleinfo);
    FEN += " ";

    // --------------------------------------------------------
    // 4. En passant square
    // --------------------------------------------------------
    if (en_passant_square)
        FEN += NotationInterface::string_from_idx(en_passant_square);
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
    bool is_white = get_turn_color() == pieces::white;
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
        bool bla = is_move_pseudolegal<is_white>(move);
        std::array<Move, 218> arr;
        int n = get_moves<full_search, is_white>(arr, king_checked<is_white>());
        std::string fen = fen_from_state();
        Display_board();
        std::cerr << "moveflag: " << move.flag << std::endl;
        for (int i = 0; i < n; ++i) {
            const Move &generated = arr[i];

            if (generated.source == move.source && generated.target == move.target) {
                std::cerr << "Same squares, different flags? " << int(generated.flag) << " vs " << int(move.flag) << '\n';
            }
        }
        assert(false);
    }
#endif
    return !is_king_check;
}

template <bool is_white> bool Board::is_move_pseudolegal(const Move move) {
    Piece piece = get_piece_at(move.source);
    constexpr Piece_t turn_color = is_white ? pieces::white : pieces::black;
    if (!(piece.get_color() == turn_color))
        return false;
    Piece target = get_piece_at(move.target);
    if (target.get_color() == turn_color)
        return false;

    assert(move.is_valid());
    ASSUME(move.flag >= 0 && move.flag <= 12);
    BB target_bb = BitBoard::one_high(move.target);
    BB source_bb = BitBoard::one_high(move.source);

    switch (move.flag) {

    case moveflag::MOVEFLAG_silent:
        if (piece.get_type() == pieces::pawn) {
            if (NotationInterface::row(move.target) != (get_pawn_promote_rank<is_white>()) && (!en_passant_square || move.target != en_passant_square) &&
                std::abs(static_cast<int>(move.target) - static_cast<int>(move.source)) != 16 &&
                target_bb & pawn_moves<is_white>(source_bb, occupancy<is_white>(), occupancy<!is_white>(), 0))
                return true;
            return false;
        } else if (piece.get_type() == pieces::rook) {
            constexpr uint8_t friendly_longsq = is_white ? 0 : 56;
            constexpr uint8_t friendly_shortsq = is_white ? 7 : 63;
            if ((move.source == friendly_longsq) || (move.source == friendly_shortsq))
                return false;
        } else if (piece.get_type() == pieces::king) {
            uint8_t kingstart = get_castle_from_sq<is_white, pieces::king, moveflag::MOVEFLAG_short_castling>();
            if (kingstart == move.source)
                return false;
        }

        if (target_bb & movegen::get_atk_bb<is_white>(move.source, occupancy(), piece.get_type()))
            return true;

        break;
    case moveflag::MOVEFLAG_pawn_double_push:
        if (piece.get_type() == pieces::pawn && NotationInterface::row(move.source) == get_pawn_pre_promote_rank<!is_white>() &&
            (target_bb & movegen::pawn_forward_moves<is_white>(source_bb, occupancy()))) {
            return true;
        }
        break;
    case moveflag::MOVEFLAG_pawn_ep_capture:
        if (piece.get_type() == pieces::pawn && en_passant_square &&
            (target_bb & movegen::pawn_attack_moves<is_white>(source_bb, 0, BitBoard::one_high(en_passant_square))))
            return true;
        break;
    case moveflag::MOVEFLAG_promote_queen:
        [[fallthrough]];
    case moveflag::MOVEFLAG_promote_bishop:
        [[fallthrough]];
    case moveflag::MOVEFLAG_promote_knight:
        [[fallthrough]];
    case moveflag::MOVEFLAG_promote_rook:
        if (piece.get_type() == pieces::pawn && NotationInterface::row(move.source) == get_pawn_pre_promote_rank<is_white>() &&
            // check it actually can go there...
            (target_bb & movegen::pawn_moves<is_white>(source_bb, occupancy<is_white>(), occupancy<!is_white>(), 0))) {
            return true;
        }
        break;
    case moveflag::MOVEFLAG_long_castling:
        [[fallthrough]];
    case moveflag::MOVEFLAG_short_castling:
        if (piece.get_type() == pieces::king &&
            (target_bb & movegen::king_castle_moves(source_bb, occupancy(), get_atk_bb<!is_white, false>(), castleinfo, turn_color))) {
            return true;
        }
        break;
    case moveflag::MOVEFLAG_remove_all_castle:
        if (piece.get_type() == pieces::king && (target_bb & movegen::king_atk_bb(source_bb))) {
            return true;
        }
        break;
    case moveflag::MOVEFLAG_remove_short_castle:
        [[fallthrough]];
    case moveflag::MOVEFLAG_remove_long_castle:
        if (piece.get_type() == pieces::rook && (target_bb & movegen::rook_atk(move.source, occupancy()))) {
            return true;
        }
        break;
    case moveflag::MOVEFLAG_null_move:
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