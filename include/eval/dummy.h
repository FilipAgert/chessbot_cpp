#pragma once
#include "eval/eval.h"

namespace Eval::Dummy {
class DummyEval : public Eval {
    int evaluate(const Board &board) override;
    void push_move(const HashDelta &, Move, const Board &) override;
    void pop_move() override;

    void reset() override;
    void init(const Board &) override;
};
} // namespace Eval::Dummy
