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

char Piece::to_char() const {
    const std::string symbols = " kqrnbp  KQRNBP";
    return symbols[v];
}
Piece Piece::from_character(char c) {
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
