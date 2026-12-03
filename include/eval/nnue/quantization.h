#pragma once

#include <cstdint>
#include <type_traits>
namespace Eval::NNUE {
template <typename T> struct QuantScale {
    static constexpr double activation = 1.0;
    static constexpr int weight_shift = 0;
    static constexpr double weight = 1.0;
};

template <> struct QuantScale<int8_t> {
    static constexpr double activation = 127.0; // [0.0, 1.0] -> [0, 127]
    static constexpr int weight_shift = 6;      // 2^6 = 64 -> [-1.98, 1.98] fits in [-127, 127]
    static constexpr double weight = static_cast<double>(1 << weight_shift);
};

template <> struct QuantScale<uint8_t> {
    static constexpr double activation = 127.0; // ClippedReLU still clamps to 127 so maddubs never overflows int16
    static constexpr int weight_shift = 6;
    static constexpr double weight = static_cast<double>(1 << weight_shift);
    // weight is the scaling of weights in the matrices from float to int.
};
template <> struct QuantScale<int16_t> {
    static constexpr double activation = 127.0;
    static constexpr int weight_shift = 8;
    static constexpr double weight = static_cast<double>(1 << weight_shift);
    // weight is the scaling of weights in the matrices from float to int.
};

template <> struct QuantScale<int32_t> {
    static constexpr double activation = 16.0;
    static constexpr int weight_shift = 4; // 2^4 = 64. We take [0, 127] ->
    static constexpr double weight = static_cast<double>(1 << weight_shift);
};
} // namespace Eval::NNUE