// Copyright 2026 Filip Agert
#pragma once

#include "core/color.h"
#include <cstdint>
#include <stdexcept>
#include <string_view>
struct File {
    enum Fl : uint8_t { A = 0, B = 1, C = 2, D = 3, E = 4, F = 5, G = 6, H = 7 };
    static constexpr std::array<Fl, 8> ALL = {A, B, C, D, E, F, G, H};
    Fl file = A;
    constexpr File(Fl f) : file(f) { assert(f <= 7); }
    File(std::string_view f);
    char as_char() const;
    auto operator<=>(const File &) const = default;
    constexpr inline uint64_t bitboard() const { return 0x0101010101010101ULL << file; }
};
struct Rank {
    enum R : uint8_t { FIRST = 0, SECOND = 1, THIRD = 2, FOURTH = 3, FIFTH = 4, SIXTH = 5, SEVENTH = 6, EIGHT = 7 };
    static constexpr std::array<R, 8> ALL = {FIRST, SECOND, THIRD, FOURTH, FIFTH, SIXTH, SEVENTH, EIGHT};
    R rank = FIRST;

    constexpr Rank(R r) : rank(r) { assert(r <= 7); }
    Rank(std::string_view rank);
    char as_char() const;
    auto operator<=>(const Rank &) const = default;
    constexpr inline uint64_t bitboard() const { return 0xFFULL << rank * 8; }
    Rank next_rank() const {
        assert(rank != EIGHT);
        return Rank(static_cast<R>(rank + 1));
    }
    Rank prev_rank() const {
        assert(rank != FIRST);
        return Rank(static_cast<R>(rank - 1));
    }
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
    S square = A1;
    explicit constexpr Square(uint8_t s) : square(S(s)){
        assert(square<=63);
    }
    constexpr Square() : square(A1){}

    constexpr Square(S s) : square(s) {
        assert(square<=63);
    }
    constexpr Square(File f, Rank r) : square(static_cast<S>(static_cast<uint8_t>(r.rank) * static_cast<uint8_t>(8) + static_cast<uint8_t>(f.file))) {
        assert(square<=63);
        
    }
    Square (std::string_view s);

    constexpr File file() const { return File(static_cast<File::Fl>(static_cast<uint8_t>(square) & 0b111)); }
    constexpr Rank rank() const { return Rank(static_cast<Rank::R>(static_cast<uint8_t>(square) / 8)); }
    
    bool adjacent(Square other) const;

    /**
     * @brief Returns the square of the other perspective. E.g. A1 becomes A8
     *
     * @return Square
     */
    constexpr Square other_perspective() const { return Square(static_cast<S>(static_cast<uint8_t>(square) ^ 56)); }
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
    constexpr inline uint64_t bitboard() const{
        return uint64_t(1) << square;
    }

    auto operator<=>(const Square& )const = default;
};

inline constexpr std::array<File, 8> ALL_FILES = {
    File(File::A), File(File::B), File(File::C), File(File::D),
    File(File::E), File(File::F), File(File::G), File(File::H)
};

inline constexpr std::array<Rank, 8> ALL_RANKS = {
    Rank(Rank::FIRST), Rank(Rank::SECOND), Rank(Rank::THIRD), Rank(Rank::FOURTH),
    Rank(Rank::FIFTH), Rank(Rank::SIXTH), Rank(Rank::SEVENTH), Rank(Rank::EIGHT)
};

inline constexpr std::array<Square, 64> ALL_SQUARES = {
    Square(Square::A1), Square(Square::B1), Square(Square::C1), Square(Square::D1), Square(Square::E1), Square(Square::F1), Square(Square::G1), Square(Square::H1),
    Square(Square::A2), Square(Square::B2), Square(Square::C2), Square(Square::D2), Square(Square::E2), Square(Square::F2), Square(Square::G2), Square(Square::H2),
    Square(Square::A3), Square(Square::B3), Square(Square::C3), Square(Square::D3), Square(Square::E3), Square(Square::F3), Square(Square::G3), Square(Square::H3),
    Square(Square::A4), Square(Square::B4), Square(Square::C4), Square(Square::D4), Square(Square::E4), Square(Square::F4), Square(Square::G4), Square(Square::H4),
    Square(Square::A5), Square(Square::B5), Square(Square::C5), Square(Square::D5), Square(Square::E5), Square(Square::F5), Square(Square::G5), Square(Square::H5),
    Square(Square::A6), Square(Square::B6), Square(Square::C6), Square(Square::D6), Square(Square::E6), Square(Square::F6), Square(Square::G6), Square(Square::H6),
    Square(Square::A7), Square(Square::B7), Square(Square::C7), Square(Square::D7), Square(Square::E7), Square(Square::F7), Square(Square::G7), Square(Square::H7),
    Square(Square::A8), Square(Square::B8), Square(Square::C8), Square(Square::D8), Square(Square::E8), Square(Square::F8), Square(Square::G8), Square(Square::H8)
};