#pragma once
#include "core/bitboard.h"
#include "utils/stack.h"
#include <cassert>
#include <cmath>
#include <cstdint>
/**
 * @brief Class for storing the occured game states for checking 3 move repetion draws.
 */
struct alignas(16) HashEntry {
    uint64_t hash;
    uint8_t num_pieces;

    inline bool operator==(const HashEntry &other) const { return hash == other.hash; }
    inline bool operator==(uint64_t hsh) const { return hash == hsh; }
    inline HashEntry operator^(uint64_t other_hash) const { return HashEntry{hash ^ other_hash, num_pieces}; }
};
class StateStack : public Stack<HashEntry, 1024> {
  public:
    void print() {
        for (int i = 0; i <= top_idx; i++) {
            BitBoard::print(stack[i].hash);
        }
    }
    /**
     * @brief Counts number of occurences of hash in stack.
     *
     * @param[[TODO:direction]] hash [TODO:description]
     * @return [TODO:description]
     */
    int count_elem(HashEntry hash) const;
    bool is_repetition(int root_idx) const;

    /**
     * @brief Resets stack.
     *
     */
    inline void reset() { top_idx = -1; }

    /**
     * @brief Checks if there are atleast some number of occurences or more in the stack
     *
     * @param[in] hash hash to check for
     * @param[in] num number of hashes in stack
     * @return true if there are at least num hashes of this hash in the stack.
     */
    int atleast_num(HashEntry hash, int num);
};
