// Copyright 2026 Filip Agert
#pragma once
#include <cstdint>
struct Color {
    enum Value : uint8_t { WHITE = 1, BLACK = 0 };
    Value v;

    Color(Value v);

    Color other();
};