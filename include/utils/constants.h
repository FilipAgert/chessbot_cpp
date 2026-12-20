// Copyright 2025 Filip Agert
#ifndef CONSTANTS_H
#define CONSTANTS_H
#include <cstdint>
inline bool const debug_mode = false;

inline uint8_t const err_val8 = 0b11111111;

inline constexpr int INF = 10000000;
inline constexpr int MAX_PLY = 128;

inline std::size_t const max_legal_moves = 218;
// maximum amount of legal moves in one turn
#endif
