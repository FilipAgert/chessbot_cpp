// Copyright 2025 Filip Agert
#include "core/bitboard.h"
#include "core/notation_interface.h"
#include <iostream>
#include <sstream>
#include <string>
using namespace dirs;
using namespace masks;
namespace BitBoard {

std::string to_string_bb(uint64_t bb) {
    std::stringstream ss;

    // File labels
    ss << "\n    a b c d e f g h\n";
    ss << "   -----------------\n";

    // Iterate ranks from 8 (index 7) down to 1 (index 0)
    for (int rank = 7; rank >= 0; --rank) {
        ss << rank + 1 << " |"; // Rank label
        for (int file = 0; file < 8; ++file) {
            int index = rank * 8 + file;
            // Check if the bit at the current square index is set
            if ((bb >> index) & 1) {
                ss << " 1"; // High bit
            } else {
                ss << " -"; // Low bit
            }
        }
        ss << " |\n";
    }
    ss << "   -----------------\n";

    return ss.str();
}

void print_full(uint64_t bb, std::string_view title) { std::cout << title <<"\n"<< BitBoard::to_string_bb(bb) << "\n"; }
} // namespace BitBoard
namespace masks {
alignas(64) const std::array<std::array<BB, 64>, 64> line_lookup = [] {
    std::array<std::array<BB, 64>, 64> arr;
    arr.fill({0ULL});

    // (row step, col step) for rank, file, NE/SW diagonal, NW/SE diagonal
    constexpr int steps[4][2] = {{0, 1}, {1, 0}, {1, 1}, {1, -1}};

    for (int i = 0; i < 64; i++) {
        int rowinit = NotationInterface::row(i);
        int colinit = NotationInterface::col(i);

        for (auto &s : steps) {
            int dr = s[0], dc = s[1];

            // Build the full line through i: walk both directions to the board edge.
            BB mask = BitBoard::one_high(i);
            for (int sign : {1, -1}) {
                int r = rowinit + sign * dr;
                int c = colinit + sign * dc;
                while (r >= 0 && r < 8 && c >= 0 && c < 8) {
                    mask |= BitBoard::one_high(NotationInterface::idx(r, c));
                    r += sign * dr;
                    c += sign * dc;
                }
            }

            // Every other square on that line maps to the same mask.
            for (int r = rowinit, c = colinit; r >= 0 && r < 8 && c >= 0 && c < 8; r += dr, c += dc) {
                int j = NotationInterface::idx(r, c);
                if (j != i)
                    arr[i][j] = mask;
            }
            for (int r = rowinit - dr, c = colinit - dc; r >= 0 && r < 8 && c >= 0 && c < 8; r -= dr, c -= dc) {
                int j = NotationInterface::idx(r, c);
                arr[i][j] = mask;
            }
        }
    }
    return arr;
}();
alignas(64) const std::array<std::array<BB, 64>, 64> rect_lookup = [] {
    std::array<std::array<BB, 64>, 64> arr;
    arr.fill({0ULL});
    for (int i = 0; i < 64; i++) {
        // Vertical:
        int rowinit = NotationInterface::row(i);
        int colinit = NotationInterface::col(i);
        BB startsq = BitBoard::one_high(i);
        for (int r = 0; r < 8; r++) {
            int j = NotationInterface::idx(r, colinit);
            BB to = BitBoard::one_high(j);
            if (i == j)
                continue;
            // Fill all between i and j.
            // If positive, move up.
            int dir = j > i ? dirs::N : dirs::S;
            BB mask = ray(startsq, dir, to);
            arr[i][j] = mask & ~startsq;
        }

        for (int c = 0; c < 8; c++) {
            int j = NotationInterface::idx(rowinit, c);
            BB to = BitBoard::one_high(j);
            // Fill all between i and j.
            // If positive, move up.
            if (i == j)
                continue;

            int dir = c > colinit ? dirs::E : dirs::W;
            BB mask = ray(startsq, dir, to);
            arr[i][j] = mask & ~startsq;
        }

        {
            // NE/SW diagonal.
            // If row > col : COL = 0.
            int c_start = (rowinit >= colinit) ? 0 : colinit - rowinit;
            int r_start = (rowinit >= colinit) ? rowinit - colinit : 0;

            for (int r = r_start, c = c_start; r < 8 && c < 8; r++, c++) {
                int j = NotationInterface::idx(r, c);

                if (i == j)
                    continue;

                BB to = BitBoard::one_high(j);

                int dir = j > i ? dirs::NE : dirs::SW;

                BB mask = ray(startsq, dir, to);
                arr[i][j] = mask & ~startsq;
            }
        }

        {
            // NW/SE diagonal.
            // row + column = constant.
            int c_start = (rowinit + colinit < 7) ? colinit + rowinit : 7;
            int r_start = (rowinit + colinit < 7) ? 0 : rowinit + colinit - 7;

            for (int r = r_start, c = c_start; r < 8 && c >= 0; r++, c--) {
                int j = NotationInterface::idx(r, c);

                if (i == j)
                    continue;

                BB to = BitBoard::one_high(j);

                int dir = j > i ? dirs::NW : dirs::SE;

                BB mask = ray(startsq, dir, to);
                arr[i][j] = mask & ~startsq;
            }
        }
    }
    return arr;
}();
alignas(64) extern const std::array<BB, 128> NS_wall_lookup = []() {
    std::array<BB, 128> arr;
    auto safe_shift = [](BB bb, int dir) constexpr -> BB { return (dir >= 0) ? (bb << dir) : (bb >> -dir); };
    for (size_t i = 0; i < 64; i++) {
        BB sq = BitBoard::one_high(i);
        for (size_t c = 0; c <= 1; c++) {
            int dir_ns = (c == 0) ? dirs::S : dirs::N;
            int dir_w = (c == 0) ? dirs::SW : dirs::NW;
            int dir_e = (c == 0) ? dirs::SE : dirs::NE;

            BB out_ns = safe_shift(sq & ~edge_mask(dir_ns), dir_ns);
            BB out_w = safe_shift(sq & ~edge_mask(dir_w), dir_w);
            BB out_e = safe_shift(sq & ~edge_mask(dir_e), dir_e);

            arr[i + 64 * c] = out_ns | out_w | out_e;
        }
    }
    return arr;
}();
alignas(64) extern const std::array<BB, 64> three_x_three = []() {
    std::array<BB, 64> arr;
    for (size_t i = 0; i < 64; i++) {
        BB out = BitBoard::one_high(i);
        out |= NS_wall_lookup[i] | NS_wall_lookup[i + 64];
        int col = NotationInterface::col(i);
        int row = NotationInterface::row(i);

        int uprow = std::min(row + 1, 7);
        int downrow = std::max(0, row - 1);
        int leftcol = std::max(col - 1, 0);
        int rightcol = std::min(col + 1, 7);
        // left
        out |= BitBoard::one_high(NotationInterface::idx(uprow, leftcol));
        out |= BitBoard::one_high(NotationInterface::idx(row, leftcol));
        out |= BitBoard::one_high(NotationInterface::idx(downrow, leftcol));

        // right
        out |= BitBoard::one_high(NotationInterface::idx(uprow, rightcol));
        out |= BitBoard::one_high(NotationInterface::idx(row, rightcol));
        out |= BitBoard::one_high(NotationInterface::idx(downrow, rightcol));

        // up
        out |= BitBoard::one_high(NotationInterface::idx(uprow, col));
        // down
        out |= BitBoard::one_high(NotationInterface::idx(downrow, col));

        arr[i] = out;
    }
    return arr;
}();
alignas(64) extern const std::array<std::array<BB, 64>, 2> behind_3xfill = []() {
    std::array<std::array<BB, 64>, 2> arr;
    for (uint8_t c = 0; c <= 1; c++) {
        for (size_t sq = 0; sq < 64; sq++) {
            BB out = BitBoard::one_high(sq);
            out |= (out & ~left) << 1;
            out |= (out & ~right) >> 1;
            if (c == 0) {
                out |= out << 8;
                out |= out << 16;
                out |= out << 32;
            } else {
                out |= out >> 8;
                out |= out >> 16;
                out |= out >> 32;
            }
            arr[c][sq] = out;
        }
    }
    return arr;
}();
} // namespace masks