// Copyright 2025 Filip Agert
#ifndef PIECE_H
#define PIECE_H

#include "core/integer_representation.h"

#include <cstdint> // for int8_t, uint8_t
#include <string>

struct PieceType {
    enum Value : uint8_t { NONE = 0, KING = 1, QUEEN = 2, ROOK = 3, KNIGHT = 4, BISHOP = 5, PAWN = 6 };
    Value v;

    PieceType(Value v);
    char to_char() const;
};

struct Piece {
  protected:
  public:
    Piece_t value;
    // Numeric constructor: 0–63 piece code, etc.
    template <typename T, typename = std::enable_if_t<std::is_integral_v<T> && !std::is_same_v<T, char>>> constexpr explicit Piece(T v) {
        value = static_cast<uint8_t>(v);
    }

    constexpr Piece() : value(pieces::none) {} // Default constructor initializes to none
    /**
     * @brief Creates and returns a piece given a character representing it. error
     * piece if nonvalid character.
     *
     * @param c
     * @return Piece
     */
    explicit Piece(char c);

    /**
     * @brief Get the type of the piece (knight, pawn, etc..)
     *
     * @return uint8_t value corresponding to type
     */
    inline constexpr uint8_t get_type() const { return value & pieces::piece_mask; }
    static constexpr uint8_t get_type(Piece_t p) { return p & pieces::piece_mask; }
    /**
     * @brief Get the color of the piece
     *
     * @return uint8_t
     */
    inline constexpr uint8_t get_color() const { return value & pieces::color_mask; }
    static constexpr uint8_t get_color(Piece_t p) { return p & pieces::color_mask; }
    /**
     * @brief Get the value of the piece. I.e. the uint8_t containing the type and
     * color information
     *
     * @return constexpr uint8_t
     */
    inline constexpr uint8_t get_value() const { return value; }
    inline void set_value(uint8_t v) { value = v; }
    /**
     * @brief Get the character representing this piece. I.e. a white pawn would
     * be P
     *
     * @return char
     */
    char get_char() const;
    /**
     * @brief Gets the character representing this piece type in lowercase
     *
     * @return [TODO:description]
     */
    char get_char_lc() const;
    void print_val() const { std::cout << "Piece value: " << (static_cast<int>(value)) << std::endl; }

    /**
     * @brief Returns the character piece symbolising the given uint8_t value.
     * Works on colors.
     *
     * @param value
     * @return char
     */
    static char char_from_val(uint8_t value) { return all_piece_symbols[value]; }
    static uint8_t piece_col_from_char(char c);
    static uint8_t piece_type_from_char(char c);
    static uint8_t piece_type_from_str(std::string s);
    static std::string str_from_piece_type(uint8_t p);
    inline static bool are_colors_equal(const Piece color1, const Piece color2) {
        return (color1.value & pieces::color_mask) == (color2.value & pieces::color_mask);
    }
    inline static bool are_types_equal(const Piece type1, const Piece type2) {
        return (type1.value & pieces::piece_mask) == (type2.value & pieces::piece_mask);
    }
    inline static bool is_valid_piece(const Piece p) {
        return (p.value & pieces::piece_mask) != pieces::none && (p.value & pieces::color_mask) != pieces::none;
    }
    inline bool operator==(const Piece &other) const { return value == other.value; }

    static const std::string white_pieces;
    static const std::string black_pieces;
    static const std::string all_piece_symbols;
};
static constexpr Piece none_piece = Piece();
#endif