#pragma once
#include "core/move.h"
#include <stdexcept>

struct KillerMoves {
    constexpr static int NUM_KILLERS = 3;
    std::array<Move, 3> killers;

    inline bool in_killers(Move m) const { return (killers[0] == m || killers[1] == m || killers[2] == m); }
    inline void insert(Move m) {
        if (killers[0] != m && killers[1] != m && killers[2] != m) {
            killers[2] = killers[1];
            killers[1] = killers[0];
            killers[0] = m;
        }
    }
    inline Move at(int idx) { return killers[idx]; }
};