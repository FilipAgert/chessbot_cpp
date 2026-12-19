// Copyright 2025 Filip Agert
#ifndef PIECE_H
#define PIECE_H

#include "core/color.h"
#include <array>
#include <cstdint> // for int8_t, uint8_t
#include <string>
struct PieceType {
    enum Value : uint8_t { NONE = 0, KING = 1, QUEEN = 2, ROOK = 3, KNIGHT = 4, BISHOP = 5, PAWN = 6 };
    Value v = NONE;

    constexpr PieceType(Value v) : v(v) {}
    constexpr PieceType() : v(NONE) {}
    PieceType(std::string s);
    char to_char() const;
    std::string to_string() const;
    auto operator<=>(const PieceType &) const = default;
    static constexpr std::array<Value, 6> ALL = {KING, QUEEN, ROOK, KNIGHT, BISHOP, PAWN};
    static constexpr std::array<Value, 4> PROMOS = {QUEEN, ROOK, KNIGHT, BISHOP};
};

struct Piece {
    enum Value : uint8_t {
        NONE = 0,
        BLACK_KING = 1,
        BLACK_QUEEN = 2,
        BLACK_ROOK = 3,
        BLACK_KNIGHT = 4,
        BLACK_BISHOP = 5,
        BLACK_PAWN = 6,
        WHITE_KING = 9,
        WHITE_QUEEN = 10,
        WHITE_ROOK = 11,
        WHITE_KNIGHT = 12,
        WHITE_BISHOP = 13,
        WHITE_PAWN = 14
    };
    static const uint8_t piece_mask = 0b111;
    auto operator<=>(const Piece &) const = default;
    Value v;
    constexpr Piece(Value v) : v(v) {}
    constexpr Piece() : v(NONE) {}

    constexpr Piece(PieceType type, Color color) : v(static_cast<Value>(static_cast<uint8_t>(type.v) | (static_cast<uint8_t>(color.v) << 3))) {}

    static Piece from_character(char c);
    constexpr inline Color color() const {
        if (v > 7)
            return Color::WHITE;
        else if (v > 0)
            return Color::BLACK;
        else if (v == 0)
            return Color::None;
        throw std::runtime_error("This piece has no color.");
    }
    constexpr inline PieceType type() const { return static_cast<PieceType::Value>(v & piece_mask); }

    constexpr inline bool is_piece() const { return v > 0; }
    char to_char() const;
    std::string to_string() const;
};
#endif