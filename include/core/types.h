#pragma once
#include "core/bitboard.h"
#include "core/coordinate.h"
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
enum class CheckType { Nocheck, SingleCheck, DoubleCheck, SliderCheck };

constexpr SearchType full_search = {SearchType::All};
constexpr SearchType full_search_qp = {SearchType::Quiet | SearchType::Captures | SearchType::QueenPromotion};
// only queen promos
constexpr SearchType quiesence_search = {SearchType::Captures | SearchType::QueenPromotion | SearchType::DisableBadSEE};
constexpr SearchType quiet_search = {SearchType::Quiet};
constexpr SearchType non_quiet_search = {SearchType::Captures | SearchType::AllPromotion};