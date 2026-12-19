// Copyright 2025 Filip Agert
#ifndef MOVE_H
#define MOVE_H
#include "core/coordinate.h"
#include "core/piece.h"
#include <cstdint>
#include <stdexcept>
#include <string>
struct Move {
    enum Flag : uint16_t {
        MOVEFLAG_silent = 0,
        MOVEFLAG_remove_short_castle = 1,
        MOVEFLAG_remove_long_castle = 2,
        MOVEFLAG_remove_all_castle = 3,
        MOVEFLAG_pawn_double_push = 4,
        MOVEFLAG_pawn_ep_capture = 5,
        MOVEFLAG_promote_queen = 6,
        MOVEFLAG_promote_bishop = 7,
        MOVEFLAG_promote_rook = 8,
        MOVEFLAG_promote_knight = 9,
        MOVEFLAG_short_castling = 10,
        MOVEFLAG_long_castling = 11,
        MOVEFLAG_null_move = 12,
    };
    uint16_t data = 0; // bits 0..3 flag(4) bits 4..9 (source) bits 10..16 (target)
    static constexpr uint16_t flag_mask = 0xFu;
    static constexpr uint16_t from_mask = 0b1111110000u;
    static constexpr uint16_t to_mask = 0b1111110000000000u;
    inline constexpr Flag flag() const { return static_cast<Flag>(data & 0xFu); }
    inline constexpr Square from() const { return Square(static_cast<Square::S>((data >> 4) & 0b111111)); }
    inline constexpr Square to() const { return Square(static_cast<Square::S>((data >> 10) & 0b111111)); }
    constexpr inline void set_flag(Flag f) { data = static_cast<uint16_t>((data & ~flag_mask) | (static_cast<uint16_t>(f) & flag_mask)); }
    inline constexpr bool is_promotion() const { return flag() >= MOVEFLAG_promote_queen && flag() <= MOVEFLAG_promote_knight; }
    inline constexpr PieceType get_promotion() const {
        Flag f = flag();
        if (f == MOVEFLAG_promote_queen)
            return PieceType::QUEEN;
        else if (f == MOVEFLAG_promote_knight)
            return PieceType::KNIGHT;
        else if (f == MOVEFLAG_promote_rook)
            return PieceType::ROOK;
        else if (f == MOVEFLAG_promote_bishop)
            return PieceType::BISHOP;
        return PieceType::NONE;
    }
    inline constexpr bool is_castle() const { return flag() == MOVEFLAG_short_castling || flag() == MOVEFLAG_long_castling; }

    explicit Move(std::string move_str) {
        if (move_str.length() < 4 || move_str.length() > 5)
            throw std::invalid_argument("Move string invalid: " + move_str);

        const Square from(move_str.substr(0, 2));
        const Square to(move_str.substr(2, 2));
        Flag f = MOVEFLAG_silent;

        if (move_str.length() == 5) {
            switch (Piece::from_character(move_str[4]).type().v) {
            case PieceType::QUEEN:
                f = MOVEFLAG_promote_queen;
                break;
            case PieceType::KNIGHT:
                f = MOVEFLAG_promote_knight;
                break;
            case PieceType::ROOK:
                f = MOVEFLAG_promote_rook;
                break;
            case PieceType::BISHOP:
                f = MOVEFLAG_promote_bishop;
                break;
            default:
                throw std::runtime_error("This promotion should not be possible");
            }
        }

        *this = Move(from, to, f);
    }
    constexpr Move(Square from, Square to, Flag f = MOVEFLAG_silent)
        : data(static_cast<uint16_t>((static_cast<uint16_t>(f) & 0xFu) | (static_cast<uint16_t>(from.square) << 4) |
                                     (static_cast<uint16_t>(to.square) << 10))) {}

    constexpr Move(Square from, Square to, PieceType promo) : Move(from, to) {
        Flag f;
        switch (promo.v) {
        case (PieceType::QUEEN):
            f = MOVEFLAG_promote_queen;
            break;
        case (PieceType::KNIGHT):
            f = MOVEFLAG_promote_knight;
            break;
        case (PieceType::ROOK):
            f = MOVEFLAG_promote_rook;
            break;
        case (PieceType::BISHOP):
            f = MOVEFLAG_promote_bishop;
            break;

        default:
            throw std::runtime_error("This is an invalid promotion");
        }
        data |= static_cast<uint16_t>(f) & 0b1111;
    }
    std::string toString() const {
        if (from() == to())
            return "0000";

        std::string out = from().to_string() + to().to_string();
        Flag f = flag();
        if (f == MOVEFLAG_promote_rook)
            out += 'r';
        else if (f == MOVEFLAG_promote_bishop)
            out += 'b';
        else if (f == MOVEFLAG_promote_queen)
            out += 'q';
        else if (f == MOVEFLAG_promote_knight)
            out += 'n';
        return out;
    }
    constexpr inline bool is_valid() const { return (flag() != MOVEFLAG_null_move ? from() != to() : true); }
    constexpr inline bool operator==(const Move &other) const { return data == other.data; }
    constexpr Move() {}
};

template <Move::Flag flag> constexpr bool is_promotion() {
    if constexpr ((flag == Move::MOVEFLAG_promote_queen) || (flag == Move::MOVEFLAG_promote_bishop) || (flag == Move::MOVEFLAG_promote_knight) ||
                  (flag == Move::MOVEFLAG_promote_rook))
        return true;
    else
        return false;
}
template <Move::Flag flag> constexpr PieceType promotion_flag() {
    if constexpr (flag == Move::MOVEFLAG_promote_queen)
        return PieceType::QUEEN;
    else if constexpr (flag == Move::MOVEFLAG_promote_rook)
        return PieceType::ROOK;
    else if constexpr (flag == Move::MOVEFLAG_promote_bishop)
        return PieceType::BISHOP;
    else if constexpr (flag == Move::MOVEFLAG_promote_knight)
        return PieceType::KNIGHT;
    else
        static_assert(flag != flag);
}

static_assert(sizeof(Move) == 2);
#endif
