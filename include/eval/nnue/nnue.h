#pragma once
#include "eval/nnue/network_io.h"
#include "eval/nnue/quantization.h"
#include <stdexcept>

namespace Eval::NNUE {
template <typename FT, typename Net, int internal_units_to_centipawns> struct NNUE {
    using FeatureTransformer = FT;
    using Network = Net;
    FeatureTransformer feature_transformer;
    Network network;

    constexpr static int IO_VERSION = 1;
    constexpr static int num_params = FeatureTransformer::num_params + Network::num_params;
    constexpr static bool WHITE_RELATIVE = FeatureTransformer::Accumulator::WHITE_RELATIVE;

    auto evaluate(const typename FeatureTransformer::Accumulator &accumulator) const {
        auto value = internal_units_to_centipawns * network.forward(accumulator.output).value();

        using LastLayer = Network::LastLayer;
        constexpr int shift = QuantScale<typename LastLayer::ScalarOut>::weight_shift;
        if constexpr (shift > 0)
            return value / (1 << shift);
        else
            return value;
    }
    void write(NetworkWriter &writer) const {
        writer.header("NNUE");
        writer.value("VERSION", IO_VERSION);
        writer.value("IUTOCP", internal_units_to_centipawns);

        writer.header("FEATURE_TRANSFORMER");
        feature_transformer.write(writer);

        writer.header("NETWORK");
        network.write(writer);
    }

    void read(NetworkReader &reader) {
        reader.expect("NNUE");
        const int version = reader.read_value<int>("VERSION");
        if (version != IO_VERSION)
            throw std::runtime_error("Wrong i/o version in loaded file");
        reader.expect_value("IUTOCP", internal_units_to_centipawns);
        reader.expect("FEATURE_TRANSFORMER");
        feature_transformer.read(reader);
        reader.expect("NETWORK");
        network.read(reader);
    }
};
} // namespace Eval::NNUE