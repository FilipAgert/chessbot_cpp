// Copyright 2025 Filip Agert
#ifndef MOVE_H
#define MOVE_H
#include "core/notation_interface.h"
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
    Flag flag : 4 = MOVEFLAG_silent;
    uint16_t source : 6 = 0;
    uint16_t target : 6 = 0;

    inline constexpr bool is_promotion() const { return flag >= MOVEFLAG_promote_queen && flag <= MOVEFLAG_promote_knight; }
    inline constexpr PieceType get_promotion() const {
        if (flag == MOVEFLAG_promote_queen)
            return PieceType::QUEEN;
        else if (flag == MOVEFLAG_promote_knight)
            return PieceType::KNIGHT;
        else if (flag == MOVEFLAG_promote_rook)
            return PieceType::ROOK;
        else if (flag == MOVEFLAG_promote_bishop)
            return PieceType::BISHOP;
        return PieceType::NONE;
    }
    inline constexpr bool is_castle() const { return flag == MOVEFLAG_short_castling || flag == MOVEFLAG_long_castling; }

    explicit Move(std::string move_str) {
        if (move_str.length() < 4 || move_str.length() > 5)
            throw std::invalid_argument("Move string invalid: " + move_str);
        int source = NotationInterface::idx_from_string(move_str.substr(0, 2));
        int target = NotationInterface::idx_from_string(move_str.substr(2, 2));
        this->source = source;
        this->target = target;
        if (move_str.length() == 5) {
            switch (Piece::from_character(move_str[4]).type().v) {
            case PieceType::QUEEN:
                this->flag = MOVEFLAG_promote_queen;
                break;
            case PieceType::KNIGHT:
                this->flag = MOVEFLAG_promote_knight;
                break;
            case PieceType::ROOK:
                this->flag = MOVEFLAG_promote_rook;
                break;
            case PieceType::BISHOP:
                this->flag = MOVEFLAG_promote_bishop;
                break;

            default:
                throw std::runtime_error("This promotion should not be possibe");
            }
        }
    }
    constexpr Move(uint8_t from, uint8_t to) {
        this->source = from;
        this->target = to;
        this->flag = MOVEFLAG_silent;
    }
    constexpr Move(uint8_t from, uint8_t to, Flag flagval) : Move(from, to) { this->flag = flagval; }
    constexpr Move(uint8_t from, uint8_t to, PieceType promo) : Move(from, to) {
        switch (promo.v) {
        case (PieceType::QUEEN):
            this->flag = MOVEFLAG_promote_queen;
            break;
        case (PieceType::KNIGHT):
            this->flag = MOVEFLAG_promote_knight;
            break;
        case (PieceType::ROOK):
            this->flag = MOVEFLAG_promote_rook;
            break;
        case (PieceType::BISHOP):
            this->flag = MOVEFLAG_promote_bishop;
            break;

        default:
            throw std::runtime_error("This is an invalid promotion");
        }
    }
    std::string toString() const {
        if (source == target)
            return "0000";

        std::string out = NotationInterface::string_from_idx(source) + NotationInterface::string_from_idx(target);
        if (flag == MOVEFLAG_promote_rook)
            out += 'r';
        else if (flag == MOVEFLAG_promote_bishop)
            out += 'b';
        else if (flag == MOVEFLAG_promote_queen)
            out += 'q';
        else if (flag == MOVEFLAG_promote_knight)
            out += 'n';
        return out;
    }
    constexpr inline bool is_valid() const { return (flag != MOVEFLAG_null_move ? source != target : true); }
    constexpr inline bool operator==(const Move &other) const { return (source == other.source) && (target == other.target) && (flag == other.flag); }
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
#endif
