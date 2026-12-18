#pragma once
#include <array>
#include <cassert>
#include <cstddef>

namespace Eval::NNUE {

template <typename Accumulator, std::size_t MaxPly = 256> struct alignas(64) AccumulatorStack {
    static_assert(sizeof(Accumulator) % 64 == 0);
    static_assert(alignof(Accumulator) >= 64);
    alignas(64) std::array<Accumulator, MaxPly> stack{};
    int top_idx = -1;

    void reset() noexcept { top_idx = -1; }

    bool empty() const noexcept { return top_idx < 0; }

    int size() const noexcept { return top_idx + 1; }

    // push gives the accumulator at top+1 as a reference.
    Accumulator &push() noexcept {
        assert(top_idx + 1 < static_cast<int>(MaxPly) && "AccumulatorStack overflow");
        return stack[++top_idx];
    }

    // Push a copy of the current top onto the next ply (useful for null moves or in-place updates)
    Accumulator &push_copy() noexcept {
        assert(!empty() && "Cannot push_copy on empty AccumulatorStack");
        assert(top_idx + 1 < static_cast<int>(MaxPly) && "AccumulatorStack overflow");
        stack[top_idx + 1] = stack[top_idx];
        return stack[++top_idx];
    }

    void pop() noexcept {
        assert(!empty() && "Cannot pop from empty AccumulatorStack");
        --top_idx;
    }

    Accumulator &top() noexcept {
        assert(!empty() && "AccumulatorStack is empty");
        return stack[top_idx];
    }

    const Accumulator &top() const noexcept {
        assert(!empty() && "AccumulatorStack is empty");
        return stack[top_idx];
    }

    // Access parent ply (e.g., prev() == previous(1)) to pass into update(prev_acc, new_acc, ...)
    Accumulator &previous(int offset = 1) noexcept {
        assert(top_idx - offset >= 0 && "AccumulatorStack underflow on previous()");
        return stack[top_idx - offset];
    }

    const Accumulator &previous(int offset = 1) const noexcept {
        assert(top_idx - offset >= 0 && "AccumulatorStack underflow on previous()");
        return stack[top_idx - offset];
    }

    Accumulator &operator[](int ply) noexcept {
        assert(ply >= 0 && ply <= top_idx);
        return stack[ply];
    }

    const Accumulator &operator[](int ply) const noexcept {
        assert(ply >= 0 && ply <= top_idx);
        return stack[ply];
    }
};

} // namespace Eval::NNUE