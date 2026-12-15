// Copyright 2025 Filip Agert
#include "core/piece.h"
#include "color.h"
#include <cstdint>
#include <stdexcept>
#include <string>
char PieceType::to_char() const {
    switch (v) {
    case KING:
        return 'K';
    case QUEEN:
        return 'Q';
    case ROOK:
        return 'R';
    case KNIGHT:
        return 'N';
    case BISHOP:
        return 'B';
    case PAWN:
        return 'P';
    case NONE:
        return '0';
    }
}
std::string PieceType::to_string() const {
    switch (v) {
    case KING:
        return "king";
    case QUEEN:
        return "queen";
    case ROOK:
        return "rook";
    case KNIGHT:
        return "knight";
    case BISHOP:
        return "bishop";
    case PAWN:
        return "pawn";
    case NONE:
        return "none";
    }
}
PieceType::PieceType(std::string s) {
    if (s == "king")
        v = KING;
    else if (s == "queen")
        v = QUEEN;
    else if (s == "rook")
        v = ROOK;
    else if (s == "bishop")
        v = BISHOP;
    else if (s == "knight")
        v = KNIGHT;
    else if (s == "pawn")
        v = PAWN;
    else if (s == "none")
        v = NONE;
    else
        throw std::runtime_error("String not accepted " + s);
}
Color Piece::color() const {
    if (v > 7)
        return Color::WHITE;
    else if (v > 0)
        return Color::BLACK;
    throw std::runtime_error("This piece has no color.");
}
PieceType Piece::type() const { return static_cast<PieceType::Value>(v & piece_mask); }

bool Piece::is_piece() const { return v > 0; }
char Piece::to_char() const {
    const std::string symbols = " KQRNBP  kqrnbp";
    return symbols[v];
}
Piece from_character(char c) {
    constexpr char a = 'b';
    Color col = c >= 'a' ? Color::BLACK : Color::WHITE;
    constexpr char dist = 'a' - 'A';
    const char upper = (col.v == Color::BLACK) ? c - dist : c;
    PieceType type = PieceType::NONE;

    if (upper == 'K')
        type = PieceType::KING;
    else if (upper == 'Q')
        type = PieceType::QUEEN;
    else if (upper == 'N')
        type = PieceType::KNIGHT;
    else if (upper == 'R')
        type = PieceType::ROOK;
    else if (upper == 'B')
        type = PieceType::BISHOP;
    else if (upper == 'P')
        type = PieceType::PAWN;
    else
        throw std::runtime_error("Unknown character:");
    return Piece(type, col);
}
Piece::Piece(Value v) : v(v) {}
Piece::Piece(PieceType type, Color color) : v(static_cast<Value>(static_cast<uint8_t>(type.v) | (static_cast<uint8_t>(color.v) << 3))) {}
