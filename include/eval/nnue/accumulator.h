#pragma once
#include "eval/nnue/feature.h"

namespace Eval::NNUE {

// absolute piece-square accumulator
struct APSAcc {
  private:
    Board &board;

  public:
    using FeatureArr = std::array<std::array<std::array<bool, 64>, 6>, 2>;
    FeatureArr features{};
    APSAcc(Board &board);
};
} // namespace Eval::NNUE