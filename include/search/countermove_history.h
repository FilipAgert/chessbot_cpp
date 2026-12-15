#pragma once
#include "core/move.h"
#include "piece.h"
#include "search/history.h"
#include <array>
#include <memory>
struct CounterMoveHistory {
    using ValueType = History::ValueType;
    using ScoreArray = std::array<std::array<ValueType, 64>, 6>;
    using MoveArray = std::array<std::array<ScoreArray, 64>, 64>;

  private:
    std::shared_ptr<MoveArray> data;
    constexpr static int MAX_HISTORY = History::MAX_HISTORY;

  public:
    constexpr static int16_t WEIGHT = 2; // multiplicative weight over normal history.
    CounterMoveHistory() : data(std::make_shared<MoveArray>()) {}
    void clear();

    inline ValueType get(Move prevmove, PieceType curr_p, uint8_t sq) const { return (*data)[prevmove.source][prevmove.target][curr_p.v - 1][sq]; }

    inline void update(Move prevmove, PieceType curr, uint8_t sq, ValueType bonus) {
        ScoreArray &arr = (*data)[prevmove.source][prevmove.target];
        ValueType clamped_bonus = std::clamp<ValueType>(bonus, -MAX_HISTORY, MAX_HISTORY);
        arr[curr.v - 1][sq] += clamped_bonus - arr[curr.v - 1][sq] * abs(clamped_bonus) / MAX_HISTORY;
    }
};