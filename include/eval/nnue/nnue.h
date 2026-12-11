#pragma once
#include "eval/nnue/network_io.h"
#include "eval/nnue/quantization.h"
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace Eval::NNUE {
template <typename FT, typename Net, int internal_units_to_centipawns> struct NNUE {
    using FeatureTransformer = FT;
    using Network = Net;
    FeatureTransformer feature_transformer;
    Network network;

    constexpr static int IO_VERSION = 2;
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
        int num_validation = reader.read_value<int>("NVALIDATION");
        std::vector<double> evals(num_validation);
        std::vector<Eigen::Matrix<int64_t, -1, 1>> features(num_validation);
        for (int i = 0; i < num_validation; i++) {
            reader.expect_value("POSITION", i);
            evals.at(i) = reader.read_value<double>("EVAL");
            reader.template read_matrix("FEATURES", features[i]);
        }
        reader.expect("FEATURE_TRANSFORMER");
        feature_transformer.read(reader);
        reader.expect("NETWORK");
        network.read(reader);

        // take gathered positions and evaluate them.
        bool failed = false;
        for (int i = 0; i < num_validation; i++) {
            typename FeatureTransformer::Accumulator acc;
            feature_transformer.reset(acc);
            for (int j = 0; j < features[i].size(); j++) {
                int key = features[i][j];
                feature_transformer.set_high(acc, key);
            }
            auto eval = evaluate(acc);
            if (eval != evals[i]) {
                std::ostringstream oss;
                failed = true;
                oss << "Reference was " << evals[i] << " but this network was " << eval;
                std::cerr << oss.str() << std::endl;
            }
        }
        if (failed) {
            throw std::runtime_error("at least one eval failed");
        }
    }
};
} // namespace Eval::NNUE