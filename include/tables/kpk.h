#pragma once
#include "tables/egtb.h"
#include "core/coordinate.h"
#include <array>
namespace Tables{
    void precompute();
    std::optional<Result> probe(const Board& board);

    class KPKTable : public EGTable{
        inline std::optional<Result> probe_res( const Board& board) const override{
            return probe(board);
        }
    };
}