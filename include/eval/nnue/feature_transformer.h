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
    using BiasVec = Eigen::Matrix<ScalarAcc, Accumulator::output_size, 1>;

    static constexpr int input_size = Accumulator::input_size;
    static constexpr int output_size = Accumulator::output_size;
    static constexpr int num_params = input_size * output_size + output_size;

    using WeightsMatrix = Eigen::Matrix<ScalarWeight, input_size, output_size, Eigen::RowMajor>;
    using Weights = Eigen::Map<WeightsMatrix, Eigen::Aligned64>;

    BiasVec biases;
    struct alignas(64) AlignedWeights {
        ScalarWeight data[input_size * output_size];
    };

    std::unique_ptr<AlignedWeights> weight_storage;
    Weights weights;

    FeatureTransformer() : biases(BiasVec::Zero()), weight_storage(std::make_unique<AlignedWeights>()), weights(weight_storage->data) {}

    void reset(Accumulator &acc) {
        if constexpr (Accumulator::WHITE_RELATIVE) {
            acc.output = biases;
        } else {
            constexpr int P = Accumulator::perspective_size();
            auto w_view = acc.white_view();
            auto b_view = acc.black_view();

            w_view = biases.template head<P>();
            b_view = biases.template segment<P>(P);
            // biases are not stm relative.
        }
    }

    void set_high(Accumulator &acc, int feat_key) { acc.output += weights.row(feat_key).transpose(); }

    void refresh(Accumulator &acc, const Board &board) const {
        std::vector<Feature> features = gather_features(board);
        if constexpr (Accumulator::WHITE_RELATIVE) {
            acc.output = biases;
            for (Feature feature : features) {
                const int key = Accumulator::key(feature);
                acc.output += weights.row(key).transpose().template cast<ScalarAcc>();
            }
        } else {
            constexpr int P = Accumulator::perspective_size;
            auto w_view = acc.white_view();
            auto b_view = acc.black_view();

            w_view = biases.template head<P>();
            b_view = biases.template segment<P>(P);

            for (Feature feature : features) {
                w_view += weights.row(Accumulator::template key<true>(feature)).transpose().template cast<ScalarAcc>();
                b_view += weights.row(Accumulator::template key<false>(feature)).transpose().template cast<ScalarAcc>();
            }
        }
    }

    void update(const Accumulator &acc_old, Accumulator &acc_new, std::span<const std::pair<Feature, int8_t>> features) const {
        if constexpr (Accumulator::WHITE_RELATIVE) {
            apply_delta(acc_old.output, acc_new.output, features, [](Feature f) { return Accumulator::key(f); });
        } else {
            apply_delta(acc_old.white_view(), acc_new.white_view(), features, [](Feature f) { return Accumulator::template key<true>(f); });
            apply_delta(acc_old.black_view(), acc_new.black_view(), features, [](Feature f) { return Accumulator::template key<false>(f); });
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

  private:
    template <typename DstVec, typename SrcVec, typename KeyFn>
    void apply_delta(const SrcVec &src, DstVec &dst, std::span<const std::pair<Feature, int8_t>> features, KeyFn &&key_fn) const {
        const auto row_scaled = [&](const std::pair<Feature, int8_t> &item) {
            const auto &[f, s] = item;
            return (static_cast<ScalarAcc>(s) * weights.row(key_fn(f)).template cast<ScalarAcc>()).transpose();
        };

        if (features.size() == 2) [[likely]] {
            dst = src + row_scaled(features[0]) + row_scaled(features[1]);
        } else if (features.size() == 3) {
            dst = src + row_scaled(features[0]) + row_scaled(features[1]) + row_scaled(features[2]);
        } else if (features.size() == 1) {
            dst = src + row_scaled(features[0]);
        } else [[unlikely]] {
            dst = src;
            for (const auto &item : features) {
                dst += row_scaled(item);
            }
        }
    }
};

} // namespace Eval::NNUE