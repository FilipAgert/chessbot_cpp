#pragma once

#include "eval/nnue/network_io.h"
#include <Eigen/Core>

namespace Eval::NNUE {
template <typename... Layers> struct AreSizesCompatible;

template <typename A, typename B, typename... Rest> struct AreSizesCompatible<A, B, Rest...> {
    static constexpr bool value = A::output_size == B::input_size && AreSizesCompatible<B, Rest...>::value;
};

template <typename A> struct AreSizesCompatible<A> {
    static constexpr bool value = true;
};

template <> struct AreSizesCompatible<> {
    static constexpr bool value = true;
};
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
    static_assert(AreSizesCompatible<Layers...>::value, "Incompatible layer sizes.");
    static_assert(AreCompatible<Layers...>::value, "Incompatible layers. Check input/output types and sizes.");
    static_assert(LastLayer::output_size == 1, "Last layer must have size 1");
    std::tuple<Layers...> layers;
    constexpr static int num_params = (Layers::num_params + ...);
    template <typename Input> auto forward(const Input &input) const { return forward_impl<0>(input, layers); }

    void write(NetworkWriter &writer) const {
        writer.value("NLAYERS", sizeof...(Layers));

        std::apply(
            [&](const auto &...layer) {
                int index = 0;
                ((writer.value("LAYER", ++index), layer.write(writer)), ...);
            },
            layers);
    }

    void read(NetworkReader &reader) {
        const int n_layers = reader.template read_value<int>("NLAYERS");

        if (n_layers != sizeof...(Layers))
            throw std::runtime_error("Network layer count mismatch");

        std::apply(
            [&](auto &...layer) {
                int index = 0;
                ((reader.expect_value("LAYER", ++index), layer.read(reader)), ...);
            },
            layers);
    }
};

} // namespace Eval::NNUE