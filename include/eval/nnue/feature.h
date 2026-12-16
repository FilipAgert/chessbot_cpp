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
    PieceType p;
    bool is_white;
    Square sq;
};

std::vector<Feature> gather_features(const Board &board);

} // namespace Eval::NNUE