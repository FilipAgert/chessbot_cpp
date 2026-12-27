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

/**
 * @brief Computes if board is 'rammed' where there is a K pawn vs K pawn endgame & the kings are on opposite sides of the board, with the in-between completely blocked off.
 * 
 */
bool blockage(const Board& board, bool is_white);
}