// Copyright 2026 Filip Agert
#pragma once

#include "core/color.h"
#include <cstdint>
#include <stdexcept>
#include <string_view>
struct File {
    enum Fl : uint8_t { A = 0, B = 1, C = 2, D = 3, E = 4, F = 5, G = 6, H = 7 };
    Fl file;
    constexpr File(Fl f) : file(f) {
        if (f > 7)
            throw std::out_of_range("file must be less than 8");
    }
    File(std::string_view f);
    char as_char() const;
};
struct Rank {
    enum R : uint8_t { FIRST = 0, SECOND = 1, THIRD = 2, FOURTH = 3, FIFTH = 4, SIXTH = 5, SEVENTH = 6, EIGHT = 7 };
    R rank;

    constexpr Rank(R r) : rank(r) {
        if (r > 7)
            throw std::out_of_range("Rank must be less than 8");
    }
    Rank(std::string_view rank);
    char as_char() const;
};
struct Square {
    // clang-format off
enum S : uint8_t {
        A1 = 0,  B1, C1, D1, E1, F1, G1, H1,
        A2 = 8,  B2, C2, D2, E2, F2, G2, H2,
        A3 = 16, B3, C3, D3, E3, F3, G3, H3,
        A4 = 24, B4, C4, D4, E4, F4, G4, H4,
        A5 = 32, B5, C5, D5, E5, F5, G5, H5,
        A6 = 40, B6, C6, D6, E6, F6, G6, H6,
        A7 = 48, B7, C7, D7, E7, F7, G7, H7,
        A8 = 56, B8, C8, D8, E8, F8, G8, H8
    };
    //clang-format on
    S square;
    explicit constexpr Square(uint8_t s) : square(S(s)){
        if (square > 63)
            throw std::out_of_range("Square must be less than 64");
    }

    constexpr Square(S s) : square(s) {
        if (square > 63)
            throw std::out_of_range("Square must be less than 64");
    }
    constexpr Square(File f, Rank r) : square(static_cast<S>(static_cast<uint8_t>(r.rank) * static_cast<uint8_t>(8) + static_cast<uint8_t>(f.file))) {
        if (square > 63)
            throw std::out_of_range("Square must be less than 64");
        
    }
    Square (std::string_view s);

    File file() const;
    Rank rank() const;

    /**
     * @brief Returns the square of the other perspective. E.g. A1 becomes A8
     *
     * @return Square
     */
    Square other_perspective() const;
    /**
     * @brief Gets the square as if board was flipped 180 degrees
     *
     * @return Square
     */
    Square rotation_180() const;

    /**
     * @brief Gets the color of the square.
     * 
     * @return Color 
     */
    Color color() const;

    std::string to_string() const;
    
    /**
     * @brief Gets this square as a bitboard.
     * 
     * @return uint64_t 
     */
    inline uint64_t bitboard() const{
        return 1 << square;
    }
};