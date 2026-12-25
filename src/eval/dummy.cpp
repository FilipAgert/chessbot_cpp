#include "eval/dummy.h"

namespace Eval::Dummy {
int DummyEval::evaluate_impl(const Board &) { return 0; }
void DummyEval::push_move(const HashDelta &, Move, const Board &) {}
void DummyEval::pop_move() {}

void DummyEval::reset() {}
void DummyEval::init(const Board &) {}
} // namespace Eval::Dummy
