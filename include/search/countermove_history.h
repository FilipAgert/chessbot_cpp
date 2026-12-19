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

    constexpr static int row_bytes = sizeof(ScoreArray);
    const ScoreArray *row_ptr(Move prevmove) const { return &(*data)[prevmove.from().square][prevmove.to().square]; }

    inline ValueType get_from_row(const ScoreArray *arr, PieceType curr_p, Square sq) const { return (*arr)[curr_p.v - 1][sq.square]; }
    inline ValueType get(Move prevmove, PieceType curr_p, Square sq) const {
        return (*data)[prevmove.from().square][prevmove.to().square][curr_p.v - 1][sq.square];
    }

    inline void update(Move prevmove, PieceType curr, Square sq, ValueType bonus) {
        ScoreArray &arr = (*data)[prevmove.from().square][prevmove.to().square];
        ValueType clamped_bonus = std::clamp<ValueType>(bonus, -MAX_HISTORY, MAX_HISTORY);
        arr[curr.v - 1][sq.square] += clamped_bonus - arr[curr.v - 1][sq.square] * abs(clamped_bonus) / MAX_HISTORY;
    }
};