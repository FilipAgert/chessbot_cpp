#pragma once

#include <Eigen/Core>

namespace Eval::NNUE {
template <typename... Layers> struct AreCompatible;

template <typename A, typename B, typename... Rest> struct AreCompatible<A, B, Rest...> {
    static constexpr bool value = A::output_size == B::input_size && std::is_same_v<typename A::Output, typename B::Input> && AreCompatible<B, Rest...>::value;
};

template <typename A> struct AreCompatible<A> {
    static constexpr bool value = true;
};

template <> struct AreCompatible<> {
    static constexpr bool value = true;
};
// does the forward pass through all the layers.
template <std::size_t I, typename Tuple, typename Input> auto forward_impl(const Input &input, const Tuple &layers) {
    if constexpr (I == std::tuple_size_v<Tuple>) {
        return input;
    } else {
        const auto &layer = std::get<I>(layers);

        auto output = layer.forward(input);

        return forward_impl<I + 1>(output, layers);
    }
}
template <typename... Layers> struct Network {
    static_assert(sizeof...(Layers) > 0);
    using FirstLayer = std::tuple_element_t<0, std::tuple<Layers...>>;
    using LastLayer = std::tuple_element_t<sizeof...(Layers) - 1, std::tuple<Layers...>>;
    static_assert(AreCompatible<Layers...>::value, "Incompatible layers. Check input/output types and sizes.");
    static_assert(LastLayer::output_size == 1, "Last layer must have size 1");

    std::tuple<Layers...> layers;
    template <typename Accumulator> auto forward(const Accumulator &accumulator) const {
        static_assert(std::is_same_v<typename Accumulator::Output, typename FirstLayer::Input>, "Accumulator output does not match first layer input.");
        return forward_impl<0>(accumulator.output(), layers);
    }
};

} // namespace Eval::NNUE