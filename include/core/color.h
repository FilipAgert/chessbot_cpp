// Copyright 2026 Filip Agert
#pragma once
#include <array>
#include <cstdint>
struct Color {
    enum Value : uint8_t { WHITE = 1, BLACK = 0 };
    Value v;

    Color(Value v);

    Color other();

    static constexpr std::array<Value, 2> COLORS = {BLACK, WHITE};
};