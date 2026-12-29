#pragma once
#include "tables/egtb.h"
namespace Tables{
    void precompute();
    std::optional<Result> probe(const Board& board);

    class KPKTable : public EGTable{
        std::optional<Result> probe_res( const Board& board) const override;
    };
}