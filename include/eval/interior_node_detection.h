#pragma once
#include "core/board.h"
namespace Eval{
    
/**
 * @brief CHecks if draw by insufficient mating material
 *
 * @param board
 * @return true
 * @return false
 */
bool insufficient_mating_material(const Board &board);
}