#ifndef NOTATION_INTERFACE_H
#define NOTATION_INTERFACE_H

#include "core/types.h"
#include "utils/constants.h"
#include <stdexcept>
#include <string>

class NotationInterface {
  public:
    /**
     * @brief Gets algebraic notation from square.
     *
     * @param idx square idx [0-63]
     * @return std::string E.g. a5
     */
    static std::string string_from_idx(const uint8_t idx);

    static std::string starting_FEN() {
        std::string s = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
        return s;
    }
    /**
     * @brief Fen standard string for printing out castling rights. '-' if no castling rights else
     * the sides.
     *
     * @param castle int containing the castling information
     * @return std::string
     */
    static std::string castling_rights(const Castling castle);
    /**
     * @brief Gets linear idx from row and col
     * @brief row (0-7)
     * @brief col (0-7)
     * @return linear idx [0-63
     */
    inline static constexpr uint8_t idx(uint8_t row, uint8_t col) { return col + row * 8; }

    /**
     * @brief Gets row, col from idx
     *
     * @param row Out: Row [0-7]
     * @param col Out: Col [0-7]
     * @param idx Square idx [0-63]
     */
    static void row_col(uint8_t &row, uint8_t &col, const uint8_t idx);
    /**
     * @brief Gets row from idx.
     *
     * @param idx Square idx [0-63]
     * @return row
     */
    inline constexpr static int row(const uint8_t idx) { return idx / 8; }
    inline constexpr static int col(const uint8_t idx) { return idx & 0b111; } // Equivalent to mod 8
    /**
     * @brief Flips perspective of index. E.g. white kingsquare -> black kingsquare
     *
     * @param i
     * @return constexpr int
     */
    inline constexpr static int idx_flip(const uint8_t i) {
        int r = row(i);
        int c = col(i);
        // flip r!
        int rb = 7 - r;
        return idx(rb, c);
    }
};

#endif
