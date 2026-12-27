// Copyright 2025 Filip Agert
#ifndef BITBOARD_H
#define BITBOARD_H
#include "coordinate.h"
#include "utils/attribute.h"
#include <array>
#include <bit>
#include <bitset>
#include <cassert>
#include <cstdint>
#include <string_view>
#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
#include <immintrin.h>
#endif
#include <iostream>
#include <string>
namespace BitBoard {

#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
#define BitLoop(X) for (; X; X = _blsr_u64(X)) // The bitloop iterates over a bitboard, repeatedly clearing the LSB.
#else
#define BitLoop(X) for (; X; X &= (X - 1)) // The bitloop iterates over a bitboard, repeatedly clearing the LSB.
#endif

#define BB uint64_t

/** \
 * @brief Shifts the bitboard in a certain direction n # of steps. Branchless execution \
 *                                                                                                 \
 * @param board board to shift \
 * @param dir direction to move in (N,E,S,W etc) \
 * @param steps How many steps to move in this direction \
 * @return shifted bitboard \
 */
[[nodiscard("The return value should be handled as a uint64_t.")]]
static inline constexpr uint64_t shift_bb(const uint64_t board, const int dir, const uint8_t steps) {
    int left_shift = (dir > 0) * dir * steps;
    int right_shift = (dir < 0) * (-dir) * steps;
    uint64_t left_mask = -(dir > 0);
    uint64_t right_mask = -(dir < 0);
    uint64_t left = (board << left_shift) & left_mask;
    uint64_t right = (board >> right_shift) & right_mask;
    return left | right;
}
/**
 * @brief Shifts the bitboard in a certain direction for 1 step. Branchless execution
 *
 * @param board board to shift
 * @param dir direction to move in (N,E,S,W etc)
 * @return shifted bitboard
 */
[[nodiscard("The return value should be handled as a uint64_t.")]]
static inline constexpr uint64_t shift_bb(const uint64_t board, const int dir) {
    int left_shift = (dir > 0) * dir;
    int right_shift = (dir < 0) * (-dir);
    uint64_t left_mask = -(dir > 0); // Generates mask of all ones, or mask of all 0s.
    uint64_t right_mask = -(dir < 0);
    uint64_t left = (board << left_shift) & left_mask;
    uint64_t right = (board >> right_shift) & right_mask;
    return left | right;
}
alignas(64) static constexpr std::array<BB, 64> one_high_precomputed = [] {
    std::array<BB, 64> local;
    for (int i = 0; i < 64; i++) {
        local[i] = 1ULL << i;
    }
    return local;
}();
[[nodiscard("The return value should be handled as a uint64_t.")]]
constexpr inline uint64_t one_high(uint8_t sq) {
    assert(sq < 64);
    return 1ULL << sq;
}
inline constexpr int bitcount(uint64_t bb) { return __builtin_popcountll(bb); }
/**
 * @brief Extracts least significant bit location. Rightmost = 0
 *
 * @param[in] bb Bitboard
 * @return lsb index
 */
inline constexpr int lsb(uint64_t bb) {
    ASSUME(bb != 0);
#if defined(__x86_64__) || defined(_M_X64)
    return _tzcnt_u64(bb);
#else
    return std::countr_zero(bb);
#endif
}
inline constexpr Square lsbsq(BB bb){
    return Square(static_cast<Square::S>(lsb(bb)));
}
inline int msb(BB bb){
    return 63 - std::countl_zero(bb);
}

inline constexpr BB lsb_bb(uint64_t bb) { return bb & -bb; }

inline constexpr uint64_t clear_lsb(uint64_t bb) {
#if defined(__x86_64__) || defined(_M_X64)
    return _blsr_u64(bb);
#elif defined(__aarch64__) || defined(_M_ARM64) || defined(__arm__)
    return bb & (bb - 1);
#else
    return bb & (bb - 1);
#endif
}

/**
 * @brief Checks if bitboard is empty
 *
 * @tparam T
 * @param bb
 */
template <typename T> inline constexpr bool bb_empty(T bb) { return bb == 0; }
template <typename T> inline constexpr bool bb_onebit(T bb) { return std::has_single_bit(bb); }
/**
 * @brief Checks if at least two bits are set.
 *
 * @tparam T
 * @param bb
 */
template <typename T> inline constexpr bool bb_atleast_twobit(T bb) { return (bb & (bb - 1)) != 0; }

/**
 * @brief Floods bitboard forward to edge of board.
 * 
 * @param bitboard 
 * @return BB 
 */
inline BB bitscan_forward(BB bitboard){
    bitboard |= bitboard << 8;
    bitboard |= bitboard << 16;
    bitboard |= bitboard << 32;
    return bitboard;
}

/**
 * @brief Bitscans forward filling board, stopping once a blocker is hit.
 * 
 * @param bitboard 
 * @param blockers 
 * @return BB 
 */
inline BB bitscan_forward(BB bitboard, BB blockers){
    BB nblock = ~blockers;
    bitboard |= (bitboard << 8) & nblock;
    bitboard |= (bitboard << 8) & nblock;
    bitboard |= (bitboard << 8) & nblock;
    bitboard |= (bitboard << 8) & nblock;
    bitboard |= (bitboard << 8) & nblock;
    bitboard |= (bitboard << 8) & nblock;
    bitboard |= (bitboard << 8) & nblock;
    return bitboard;
}
/**
 * @brief Floods bitboard backward to edge of board.
 * 
 * @param bitboard 
 * @return BB 
 */
inline BB bitscan_backward(BB bitboard){
    bitboard |= bitboard >> 8;
    bitboard |= bitboard >> 16;
    bitboard |= bitboard >> 32;
    return bitboard;
}
/**
 * @brief Sets bits high that are north of the bits high in input board.
 * 
 * @param bb 
 * @return BB 
 */
inline BB all_bits_above(BB bb){
    if (bb == 0)[[unlikely]]
        return 0;
    Square ms = Square(msb(bb));
    Rank ms_r = ms.rank();
    if (ms_r == Rank::EIGHT)[[unlikely]]
        return 0;
    Rank above = ms_r.next_rank();
    return bitscan_forward(above.bitboard());
}
/**
 * @brief Sets all bit high that are south of the southernmost bit.
 * 
 * @param bb 
 * @return BB 
 */
inline BB all_bits_below(BB bb){
    if (bb == 0)[[unlikely]]
        return 0;
    Square ls = Square(lsb(bb));
    Rank ls_r = ls.rank();
    if (ls_r == Rank::FIRST)[[unlikely]]
        return 0;
    Rank below = ls_r.prev_rank();
    return bitscan_backward(below.bitboard());
}
//Fills L/R entire rank.
inline BB rank_fill(BB bb){
    constexpr BB A = File(File::A).bitboard();
    constexpr BB B = File(File::B).bitboard();
    constexpr BB C = File(File::C).bitboard();
    constexpr BB D = File(File::D).bitboard();
    constexpr BB E = File(File::E).bitboard();
    constexpr BB F = File(File::F).bitboard();
    constexpr BB G = File(File::G).bitboard();
    constexpr BB H = File(File::H).bitboard();
    bb |= (bb&~A) << 1;
    bb |= (bb&~(A|B)) << 2;
    bb |= (bb&~(A|B|C|D)) <<4;
    bb |= (bb&~H) >> 1;
    bb |= (bb&~(G|H)) >> 2;
    bb |= (bb&~(E|F|H|G)) >> 4;
    return bb;
}
inline BB east_one(BB bb){
    return (bb & ~File(File::H).bitboard()) << 1;
}
inline BB west_one(BB bb){
    return (bb & ~File(File::A).bitboard()) >> 1;
}
inline BB north_one(BB bb){
    return (bb & ~Rank(Rank::EIGHT).bitboard()) << 8;
}
inline BB south_one(BB bb){
    return (bb & ~Rank(Rank::FIRST).bitboard()) >>8;
}

inline BB flip_180(BB bb) {
    // Swap 32-bit halves, then 16-bit, 8-bit, 4-bit, 2-bit, 1-bit.
    bb = ((bb & 0xFFFFFFFF00000000ULL) >> 32) | ((bb & 0x00000000FFFFFFFFULL) << 32);
    bb = ((bb & 0xFFFF0000FFFF0000ULL) >> 16) | ((bb & 0x0000FFFF0000FFFFULL) << 16);
    bb = ((bb & 0xFF00FF00FF00FF00ULL) >>  8) | ((bb & 0x00FF00FF00FF00FFULL) <<  8);
    bb = ((bb & 0xF0F0F0F0F0F0F0F0ULL) >>  4) | ((bb & 0x0F0F0F0F0F0F0F0FULL) <<  4);
    bb = ((bb & 0xCCCCCCCCCCCCCCCCULL) >>  2) | ((bb & 0x3333333333333333ULL) <<  2);
    bb = ((bb & 0xAAAAAAAAAAAAAAAAULL) >>  1) | ((bb & 0x5555555555555555ULL) <<  1);
    return bb;
}
/**
 * @brief Gets bitboard as a string of 0 and 1.
 */
inline std::string bb_str(uint64_t bb) {
    std::bitset<64> b(bb);
    return b.to_string();
}
inline void print(uint64_t bb) { std::cout << bb_str(bb) << "\n"; }

/**
 * @brief Gets bitboard as a 8x8 square filled with 1s. 0s are empty squares.
 *
 * @param[[TODO:direction]] bb [TODO:description]
 */
std::string to_string_bb(uint64_t bb);
void print_full(uint64_t bb, std::string_view title = "");
[[nodiscard("The return value should be handled as a uint64_t.")]]
static inline constexpr uint64_t bb_from_array(std::array<uint8_t, 64> arr) {
    uint64_t bb = 0;
    for (int i = 0; i < 64; i++) {
        if (arr[i] > 0)
            bb |= 1ULL << i;
    }
    return bb;
}
}; // namespace BitBoard

namespace dirs {
// Directions. Each direction changes an idx by the corresponding amount.
static constexpr int N = 8;
static constexpr int E = 1;
static constexpr int S = -8;
static constexpr int W = -1;
static constexpr int SW = S + W;
static constexpr int NE = N + E;
static constexpr int SE = S + E;
static constexpr int NW = N + W;
} // namespace dirs

namespace masks { // Containing masks for bitboards. E.g. mask out top row or someth(ing similar.
static constexpr uint64_t bottom = 0b11111111;
static constexpr uint64_t top = BitBoard::shift_bb(bottom, dirs::N, 7);
static constexpr uint64_t left = 0x0101010101010101;
static constexpr uint64_t right = BitBoard::shift_bb(left, dirs::E, 7);
static constexpr uint64_t sides = left | right;
static constexpr uint64_t topbot = top | bottom;
static constexpr uint64_t fill = 0xFFFFFFFFFFFFFFFF;
static constexpr uint64_t around = sides | topbot;
static constexpr uint64_t black_squares = []() {
    uint64_t out = 0;
    // a1 is black.
    for (int row = 0; row < 8; row++) {
        bool c0black = row % 2 == 0;
        for (int col = 0; col < 8; col++) {
            if (c0black)
                out |= BitBoard::one_high(row * 8 + col);
            c0black = !c0black;
        }
    }
    return out;
}();
static constexpr uint64_t white_squares = ~black_squares;
[[nodiscard("The return value should be handled as a uint64_t.")]]
static inline constexpr uint64_t row(uint8_t r) {
    return bottom << 8 * r;
} // mask for row.
[[nodiscard("The return value should be handled as a uint64_t.")]]
static inline constexpr uint64_t col(uint8_t c) {
    return left << c;
} // mask for col.

static constexpr uint64_t edge_mask(int dir) {
    uint64_t outmask = 0;
    switch (dir) {
    case dirs::E:
        outmask = right;
        break;
    case dirs::W:
        outmask = left;
        break;
    case dirs::S:
        outmask = bottom;
        break;
    case dirs::N:
        outmask = top;
        break;
    case dirs::NE:
        outmask = top | right;
        break;
    case dirs::NW:
        outmask = top | left;
        break;
    case dirs::SE:
        outmask = bottom | right;
        break;
    case dirs::SW:
        outmask = bottom | left;
        break;
    default:
        std::cerr << "err: wrong dir" << std::endl;
        abort();
        break;
    }
    return outmask;
}
/*
 * @brief Shoots ray from origin, up to edge of board and returns the corresponding bitboard.
 *
 * @param origin
 * @param dir
 * @return uint64_t
 */
constexpr uint64_t ray(const uint64_t origin, const int dir, const uint64_t blocker_bb, const int steps) {
    // How to ensure no wrap-around?
    uint64_t hit = origin;
    uint64_t mask = edge_mask(dir) | blocker_bb; // The edge mask ensures we do not wrap-around.The blocker
                                                 // mask ensures that we do not keep going through somebody.
    hit |= BitBoard::shift_bb(~edge_mask(dir) & hit,
                              dir); // Take first step without the blocker bb, since the blocker bb includes self.
    for (int i = 2; i <= steps; i++) {
        hit |= BitBoard::shift_bb((~mask) & hit,
                                  dir); // Shift the mask in dir direction, but only on non-masked places.
    }
    return hit & ~origin; // Exclude origin, since the piece does not attack itself.
}
constexpr uint64_t ray(const uint64_t origin, const int dir, const uint64_t blocker_bb) { return ray(origin, dir, blocker_bb, 7); }
constexpr uint64_t ray(const uint64_t origin, const int dir) { return ray(origin, dir, 0, 7); }

/**
 * @brief Ray but ignores the first hit.
 *
 * @param[in] origin location of xray shot
 * @param[in] dir direction of ray
 * @param[in] blocker_bb bb of occupancy
 * @return bb of ray
 */
constexpr BB xray(const BB origin, const int dir, const BB occ) {
    BB mask = edge_mask(dir);                                   // The edge mask ensures we do not wrap-around.The blocker
                                                                // mask ensures that we do not keep going through somebody.
    BB hit = BitBoard::shift_bb(~edge_mask(dir) & origin, dir); // Take first step without the blocker bb, since the blocker bb includes self.
    BB enhits = hit & occ;
    for (int i = 2; i <= 7 && BitBoard::bitcount(enhits) < 2; i++, enhits |= hit & occ) {
        hit |= BitBoard::shift_bb((~mask) & hit, dir); // Shift the mask in dir direction, but only on non-masked places.
    }
    return hit;
}
/**
 * @brief For king safety. Looksup bitboard of the three squares in front of a square.
 *  Indexed by square + 64*is_white
 */
alignas(64) extern const std::array<BB, 128> NS_wall_lookup;
/**
 * @brief Mask of squares in between from (exclusive) to (inclusive). If rect_lookup[i][i] return 0.
 *
 * @param[in] from from square. not included in mask
 * @param[in] to to square. included in mask.
 */
alignas(64) extern const std::array<std::array<BB, 64>, 64> rect_lookup;
/**
 * @brief Mask of squares across entire board (edge-to-edge) from defined by points a,b. if not in a line, returns 0
 *
 * @param[in] from from square. not included in mask
 * @param[in] to to square. included in mask.
 */
alignas(64) extern const std::array<std::array<BB, 64>, 64> line_lookup;

// 3x3 blob on top of square.
alignas(64) extern const std::array<BB, 64> three_x_three;
// fill array of all squares behind a square and adjacent files. [0] = black [1] = white
alignas(64) extern const std::array<std::array<BB, 64>, 2> behind_3xfill;

} // namespace masks
#endif
