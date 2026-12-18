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
struct FeatureDelta {
    std::array<Feature, 2> sub;
    std::array<Feature, 2> add;
    uint8_t nsub = 0, nadd = 0;
};

template <typename Acc, typename ScalarWeight = typename Acc::ScalarType> struct alignas(64) FeatureTransformer {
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

    alignas(64) BiasVec biases;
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

    void update(const Accumulator &acc_old, Accumulator &acc_new, const FeatureDelta &fd) const {
        if constexpr (Accumulator::WHITE_RELATIVE) {
            apply_delta(acc_old.output, acc_new.output, fd, [](Feature f) { return Accumulator::key(f); });
        } else {
            apply_delta(acc_old.white_view(), acc_new.white_view(), fd, [](Feature f) { return Accumulator::template key<true>(f); });
            apply_delta(acc_old.black_view(), acc_new.black_view(), fd, [](Feature f) { return Accumulator::template key<false>(f); });
        }
    }

  private:
    template <typename DstVec, typename SrcVec, typename KeyFn> void apply_delta(const SrcVec &src, DstVec &dst, const FeatureDelta &fd, KeyFn &&key_fn) const {
        const auto row = [&](const Feature &f) { return weights.row(key_fn(f)).template cast<ScalarAcc>().transpose(); };
        const auto &s = fd.sub;
        const auto &a = fd.add;

        if (fd.nsub == 1 && fd.nadd == 1) [[likely]] {
            dst = src - row(s[0]) + row(a[0]); // quiet move / promotion
        } else if (fd.nsub == 2 && fd.nadd == 1) {
            dst = src - row(s[0]) - row(s[1]) + row(a[0]); // capture
        } else if (fd.nsub == 2 && fd.nadd == 2) {
            dst = src - row(s[0]) - row(s[1]) + row(a[0]) + row(a[1]); // castling
        } else [[unlikely]] {
            dst = src; // null move
        }
    }
};

} // namespace Eval::NNUE