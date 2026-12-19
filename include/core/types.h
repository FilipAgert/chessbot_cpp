#pragma once
#include "core/bitboard.h"
#include "core/coordinate.h"
#include "core/move.h"
#include <cstdint>
struct PinInfo {
    Square kingloc;
    BB rook_pinmask;
    BB bishop_pinmask;
    BB rook_pinners;
    BB bishop_pinners;
};
struct SearchType {
    uint8_t data;
    static constexpr uint8_t Quiet = 0b00000001;    // does not alter material
    static constexpr uint8_t Captures = 0b00000010; // ep capture included.
    static constexpr uint8_t QueenPromotion = 0b00000100;
    static constexpr uint8_t OtherPromotion = 0b00001000;
    static constexpr uint8_t DisableBadSEE = 0b00010000;
    static constexpr uint8_t AllPromotion = QueenPromotion | OtherPromotion;
    static constexpr uint8_t All = Quiet | Captures | AllPromotion;
    constexpr inline bool gen_quiet() const { return (data & Quiet) == Quiet; }
    constexpr inline bool dont_gen_quiet() const { return (data & Quiet) == 0; }
    constexpr inline bool gen_captures() const { return (data & Captures) == Captures; }
    constexpr inline bool gen_all_promotions() const { return (data & AllPromotion) == AllPromotion; }
    constexpr inline bool gen_queen_promotions() const { return (data & QueenPromotion) == QueenPromotion; }
    constexpr inline bool disable_bad_see() const { return (data & DisableBadSEE) == DisableBadSEE; }
};
struct Castling {
    uint8_t data = 0;
    static constexpr uint8_t cast_white_kingside = 0b1;
    static constexpr uint8_t cast_white_queenside = 0b10;
    static constexpr uint8_t cast_black_kingside = 0b100;
    static constexpr uint8_t cast_black_queenside = 0b1000;
    static constexpr uint8_t cast_white_mask = 0b0011;
    static constexpr uint8_t cast_black_mask = 0b1100;

    template <Color color, Move::Flag flag> inline void remove() {
        if constexpr (flag == Move::MOVEFLAG_remove_all_castle || flag == Move::MOVEFLAG_short_castling || flag == Move::MOVEFLAG_long_castling) {
            if constexpr (color == Color::WHITE)
                data &= ~cast_white_mask;
            else
                data &= ~cast_black_mask;
        } else if constexpr (flag == Move::MOVEFLAG_remove_long_castle) {
            if constexpr (color == Color::WHITE)
                data &= ~cast_white_queenside;
            else
                data &= ~cast_black_queenside;
        } else if constexpr (flag == Move::MOVEFLAG_remove_short_castle) {
            if constexpr (color == Color::WHITE)
                data &= ~cast_white_kingside;
            else
                data &= ~cast_black_kingside;
        } else {
            // do nothing
        }
    }

    bool inline operator==(const Castling &other) const { return data == other.data; }
};
enum class CheckType { Nocheck, SingleCheck, DoubleCheck, SliderCheck };

constexpr SearchType full_search = {SearchType::All};
constexpr SearchType full_search_qp = {SearchType::Quiet | SearchType::Captures | SearchType::QueenPromotion};
// only queen promos
constexpr SearchType quiesence_search = {SearchType::Captures | SearchType::QueenPromotion | SearchType::DisableBadSEE};
constexpr SearchType quiet_search = {SearchType::Quiet};
constexpr SearchType non_quiet_search = {SearchType::Captures | SearchType::AllPromotion};