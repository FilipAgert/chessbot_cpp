#pragma once
#include <array>
#include <cassert>
#include <cstddef>

template <typename T, size_t N> class Stack {
  protected:
    int top_idx = -1;
    static constexpr int size = N;
    std::array<T, size> stack;

  public:
    inline int len() { return top_idx + 1; }

    inline void push(T item) {
        stack[++top_idx] = std::move(item);
        assert(top_idx < size);
    }
    inline void pop() {
        assert(top_idx >= 0);
        top_idx--;
    }
    inline T top() {
        assert(top_idx >= 0);
        return stack[top_idx];
    }
    inline T &peek() {
        assert(top_idx >= 0);
        return stack[top_idx];
    }
    inline bool empty() const { return top_idx == -1; }

    /**
     * @brief Resets stack.
     *
     */
    inline void reset() { top_idx = -1; }
};