// Copyright 2025 Filip Agert
#include "core/notation_interface.h"
#include "core/types.h"
#include <string>

std::string NotationInterface::castling_rights(const Castling castle) {
    std::string builder = "";
    if (castle.data & Castling::cast_white_kingside)
        builder.push_back('K');
    if (castle.data & Castling::cast_white_queenside)
        builder.push_back('Q');
    if (castle.data & Castling::cast_black_kingside)
        builder.push_back('k');
    if (castle.data & Castling::cast_black_queenside)
        builder.push_back('q');
    if (builder.length() == 0)
        builder = "-";
    return builder;
}

std::string NotationInterface::string_from_idx(const uint8_t idx) {
    uint8_t row, col;
    row_col(row, col, idx);
    char r = 'a' + col;
    char c = '1' + row;
    std::string s = std::string() + r + c;
    return s;
}

void NotationInterface::row_col(uint8_t &row, uint8_t &col, const uint8_t idx) {
    col = idx % 8;
    row = idx / 8;
}