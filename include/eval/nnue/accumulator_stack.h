#pragma once
#include <array>

namespace Eval::NNUE {
template <typename Accumulator, int MaxPly = 256> struct AccumulatorStack {
    std::array<Accumulator, MaxPly> stack;
};
} // namespace Eval::NNUE