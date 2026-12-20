#pragma once
#include "core/coordinate.h"
#include "core/piece.h"
#include <algorithm>
#include <array>
#include <assert.h>
#include <cstdint>
#include <limits>
struct History {
    using ValueType = int16_t;
    constexpr static int MAX_HISTORY = 16384;
    using HistoryArr = std::array<std::array<ValueType, 64>, 6>;

  private:
    HistoryArr white_history;
    HistoryArr black_history;
    constexpr static std::array<int16_t, 64> EMPTY = []() {
        std::array<int16_t, 64> arr;
        for (size_t i = 0; i < 64; i++) {
            arr[i] = 0;
        }
        return arr;
    }();
    static_assert(MAX_HISTORY < std::numeric_limits<int16_t>::max(), "This is used in moveordering where we store morescore as int16_t.");

    template <bool is_white> inline HistoryArr &arr() {
        if constexpr (is_white) {
            return white_history;
        } else {
            return black_history;
        }
    }
    template <bool is_white> inline const HistoryArr &arr() const {
        if constexpr (is_white) {
            return white_history;
        } else {
            return black_history;
        }
    }

  public:
    History();
    void reset_history();

    template <bool is_white> inline int16_t get(PieceType piece, Square to) const {
        const HistoryArr &h = arr<is_white>();
        assert(piece.v > 0 && piece.v <= 6);
        return h[piece.v - 1][to.square];
    }

    template <bool is_white> inline void update(PieceType piece, Square to, int bonus) {
        HistoryArr &h = arr<is_white>();
        int16_t clamped_bonus = static_cast<int16_t>(std::clamp(bonus, -MAX_HISTORY, MAX_HISTORY));
        assert(piece.v > 0 && piece.v <= 6);
        h[piece.v - 1][to.square] += clamped_bonus - h[piece.v - 1][to.square] * abs(clamped_bonus) / MAX_HISTORY;
    }
};