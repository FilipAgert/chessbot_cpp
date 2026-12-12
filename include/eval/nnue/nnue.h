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

    auto evaluate(const typename FeatureTransformer::Accumulator &accumulator, bool white_to_move) const {
        using LastLayer = Network::LastLayer;
        constexpr int64_t s_W = int64_t(1) << QuantScale<typename LastLayer::WeightScalar>::weight_shift;
        constexpr int64_t s_O = int64_t(QuantScale<typename LastLayer::ScalarOut>::activation);
        constexpr int64_t div = s_W * s_O;

        const int64_t raw = network.forward(accumulator.stm_view(white_to_move)).value(); // = s_W*s_O*x
        const int64_t num = raw * internal_units_to_centipawns;                           // x*400*div
        return int((num >= 0 ? num + div / 2 : num - div / 2) / div);                     // symmetric rounding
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
        std::optional<int> num_validation;
        num_validation = reader.try_read_value<int>("NVALIDATION");
        std::vector<double> evals(num_validation.value_or(0));
        std::vector<int> stm(num_validation.value_or(0));
        std::vector<Eigen::Matrix<int64_t, -1, 1>> features(num_validation.value_or(0));
        for (int i = 0; i < num_validation.value_or(0); i++) {
            reader.expect_value("POSITION", i);
            stm.at(i) = reader.read_value<int>("WTM");
            evals.at(i) = reader.read_value<double>("EVAL");
            reader.template read_matrix("FEATURES", features[i]);
        }
        reader.expect("FEATURE_TRANSFORMER");
        feature_transformer.read(reader);
        reader.expect("NETWORK");
        network.read(reader);

        // take gathered positions and evaluate them.
        bool failed = false;
        int err = 0;
        for (int i = 0; i < num_validation; i++) {
            typename FeatureTransformer::Accumulator acc;
            feature_transformer.reset(acc);
            for (int j = 0; j < features[i].size(); j++) {
                int key = features[i][j];
                feature_transformer.set_high(acc, key);
            }
            bool wtm = stm.at(i) == 1;
            auto eval = evaluate(acc, wtm);
            if (eval != evals[i]) {
                std::ostringstream oss;
                failed = true;
                err = std::max(err, std::abs(eval - static_cast<int>(evals[i])));
                oss << "Reference was " << evals[i] << " but this network was " << eval;
                std::cerr << oss.str() << std::endl;
            }
        }
        if (failed && err > 30) {
            throw std::runtime_error("at least one eval failed");
        }
    }
};
} // namespace Eval::NNUE