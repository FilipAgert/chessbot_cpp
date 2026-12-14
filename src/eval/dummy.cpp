#include "eval/dummy.h"

namespace Eval::Dummy {
int DummyEval::evaluate(const Board &board) { return 0; }
void DummyEval::push_move(const HashDelta &, Move, const Board &) {}
void DummyEval::pop_move(Move, const Board &) {}

void DummyEval::reset() {}
void DummyEval::init(Board &) {}
} // namespace Eval::Dummy
