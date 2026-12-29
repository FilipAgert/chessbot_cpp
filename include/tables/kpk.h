#pragma once
#include "tables/egtb.h"
namespace Tables{
    void precompute_kpk();
    std::optional<Result> probe(const Board& board);

    class KPKTable : public EGTable{
        public:
        std::optional<Result> probe_res( const Board& board) const override;
        void init() override;
    };
}