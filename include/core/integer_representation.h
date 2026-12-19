// Copyright 2025 Filip Agert
#ifndef INTEGER_REP_H
#define INTEGER_REP_H
#include <array>
#include <cstdint>

enum class SearchNodeType : uint8_t { invalid = 0, lb = 1, ub = 2, exact = 3, timeout = 4 };
namespace castling {
static constexpr uint8_t cast_white_kingside = 0b1;
static constexpr uint8_t cast_white_queenside = 0b10;
static constexpr uint8_t cast_black_kingside = 0b100;
static constexpr uint8_t cast_black_queenside = 0b1000;
static constexpr uint8_t cast_white_mask = 0b0011;
static constexpr uint8_t cast_black_mask = 0b1100;
}; // namespace castling

#endif
