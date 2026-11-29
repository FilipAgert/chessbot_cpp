#pragma once
#include "core/move.h"
#include <stdexcept>

struct KillerMoves {
    std::pair<Move, Move> killers;

    inline bool in_killers(Move m) const { return (killers.first == m || killers.second == m); }
    inline void insert(Move m) {
        if (killers.first != m && killers.second != m) {
            killers.second = killers.first;
            killers.first = m;
        }
    }
    inline Move at(int idx) {
        if (idx == 0)
            return killers.first;
        else if (idx == 1)
            return killers.second;
        throw std::runtime_error("Out of bounds");
    }
    constexpr static int NUM_KILLERS = 2;
};