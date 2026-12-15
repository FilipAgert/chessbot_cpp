// Copyright 2026 Filip Agert
#pragma once
#include <array>
#include <cstdint>
struct Color {
    enum Value : uint8_t { WHITE = 1, BLACK = 0 };
    Value v;

    constexpr Color(Value v) : v(v) {}

    constexpr Color other() { return Color(static_cast<Value>(v ^ 0b1)); }

    static constexpr std::array<Value, 2> COLORS = {BLACK, WHITE};
};