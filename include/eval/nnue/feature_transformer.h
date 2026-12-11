#pragma once
#include "eval/nnue/feature.h"
#include "eval/nnue/network_io.h"
#include "eval/nnue/quantization.h"
#include <Eigen/Core>
#include <span>

namespace Eval::NNUE {
template <typename T>
concept HasKey = requires(Feature feature) {
    { T::key(feature) } -> std::same_as<int>;
};

template <typename Acc, typename ScalarWeight = typename Acc::ScalarType> struct FeatureTransformer {
    using Accumulator = Acc;
    static_assert(HasKey<Accumulator>, "Accumulator must provide static int key(Feature)");

    using ScalarAcc = typename Accumulator::ScalarType;
    using WeightType = ScalarWeight;
    using Output = typename Accumulator::Output;

    static constexpr int input_size = Accumulator::input_size;
    static constexpr int output_size = Accumulator::output_size;
    static constexpr int num_params = input_size * output_size + output_size;

    using WeightsMatrix = Eigen::Matrix<ScalarWeight, input_size, output_size, Eigen::RowMajor>;
    using Weights = Eigen::Map<WeightsMatrix, Eigen::Aligned64>;

    Output biases;
    struct alignas(64) AlignedWeights {
        ScalarWeight data[input_size * output_size];
    };

    std::unique_ptr<AlignedWeights> weight_storage;
    Weights weights;

    FeatureTransformer() : weight_storage(std::make_unique<AlignedWeights>()), weights(weight_storage->data) {}
    void reset(Accumulator &acc) { acc.output = biases; }
    void set_high(Accumulator &acc, int feat_key) { acc.output += weights.row(feat_key).transpose(); }
    void refresh(Accumulator &acc, const Board &board) const {
        std::vector<Feature> features = gather_features(board);
        acc.output = biases;
        for (Feature feature : features) {
            int key = Accumulator::key(feature);
            acc.output += weights.row(key).transpose();
        }
    }
    void update(const Accumulator &acc_old, Accumulator &acc_new, std::span<const std::pair<Feature, int8_t>> features) const {
        if (features.size() == 2) {
            // Quiet move: moved from (-), moved to (+)
            const auto &[f0, s0] = features[0];
            const auto &[f1, s1] = features[1];
            acc_new.output = acc_old.output + (s0 * weights.row(Accumulator::key(f0)) + s1 * weights.row(Accumulator::key(f1))).transpose();
        } else if (features.size() == 3) {
            // Capture / promotion.
            const auto &[f0, s0] = features[0];
            const auto &[f1, s1] = features[1];
            const auto &[f2, s2] = features[2];
            acc_new.output =
                acc_old.output +
                (s0 * weights.row(Accumulator::key(f0)) + s1 * weights.row(Accumulator::key(f1)) + s2 * weights.row(Accumulator::key(f2))).transpose();
        } else if (features.size() == 1) {
            // unknown. for completion.
            const auto &[f0, s0] = features[0];
            acc_new.output = acc_old.output + (s0 * weights.row(Accumulator::key(f0))).transpose();
        } else {
            // Fallback (e.g., castling with 4 features or null move with 0)
            acc_new.output = acc_old.output;
            for (const auto &[f, s] : features) {
                acc_new.output += (s * weights.row(Accumulator::key(f))).transpose();
            }
        }
    }

    void write(NetworkWriter &writer) const {
        writer.header("ACCUMULATOR");
        Accumulator::write(writer);
        writer.value("INPUT_SIZE", input_size);
        writer.value("OUTPUT_SIZE", output_size);
        writer.write_matrix("BIASES", biases);
        writer.write_matrix("WEIGHTS", weights);
    }

    void read(NetworkReader &reader) {
        reader.expect("ACCUMULATOR");
        Accumulator::read(reader);
        constexpr double scale = QuantScale<ScalarAcc>::activation;
        reader.expect_value("INPUT_SIZE", input_size);
        reader.expect_value("OUTPUT_SIZE", output_size);
        reader.read_matrix("BIASES", biases, scale);
        reader.read_matrix("WEIGHTS", weights, scale);
    }
};

} // namespace Eval::NNUE