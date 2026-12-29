#pragma once
#include "tables/egtb.h"
#include "core/coordinate.h"
#include <array>
namespace Tables{
    void precompute();
    std::optional<Result> probe(const Board& board);
}