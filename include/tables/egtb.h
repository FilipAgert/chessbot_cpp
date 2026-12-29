#pragma once

#include "core/board.h"
#include "core/move.h"
#include <optional>

namespace Tables{
enum class Result : uint8_t{WHITE, DRAW, BLACK};
struct EGTBProbe{
    Result res;
    Move bestmove;
};


class EGTable{
    public:
    virtual ~EGTable() = default;
    /**
     * @brief Probes result from a board position
     * 
     * @param board 
     * @return Result 
     */
    virtual std::optional<Result> probe_res(const Board& board) const = 0;
    /**
     * @brief Initializes and precomputes endgame table. This could e.g. be loading a file, or computing the table.
     * 
     */
    virtual void init() = 0;
    
    /**
     * @brief For use when a board state is not in a table, but some of the legal moves may be. 
     * 
     * @param board 
     * @return true 
     * @return false 
     */
    bool has_forced_win(Board & board) const;
};

}