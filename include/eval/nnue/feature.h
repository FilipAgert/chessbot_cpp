#pragma once
#include "core/board.h"
#include "core/piece.h"
#include <vector>

/**
 * @brief Accumulators for NNUE.
 *
 */

namespace Eval::NNUE {
struct Feature {
    uint8_t kingloc;
    Piece_t p;
    bool is_white;
    uint8_t sq;
};

constexpr int MAX_NUM_FEATURES = 32;

std::vector<Feature> gather_features(Board &board);

} // namespace Eval::NNUE