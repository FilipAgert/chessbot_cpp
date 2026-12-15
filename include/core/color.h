// Copyright 2026 Filip Agert
#pragma once
#include <array>
#include <cstdint>
#include <stdexcept>
struct Color {
    enum Value : uint8_t { WHITE = 1, BLACK = 0, None = 2 };
    Value v;

    constexpr Color(Value v) : v(v) {}

    constexpr Color other() {
        if (v == None)
            throw std::runtime_error("Invalid starting color");
        return Color(static_cast<Value>(v ^ 0b1));
    }
    auto operator<=>(const Color &) const = default;
    static constexpr std::array<Value, 2> COLORS = {BLACK, WHITE};
    static Color from_char(char c);
    char to_char() const;
};