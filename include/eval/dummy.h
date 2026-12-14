#pragma once
#include "eval/eval.h"

namespace Eval::Dummy {
class DummyEval : public Eval {
    int evaluate(const Board &board) override;
    void push_move(const HashDelta &, Move, const Board &) override;
    void pop_move(Move, const Board &) override;

    void reset() override;
    void init(Board &) override;
};
} // namespace Eval::Dummy
