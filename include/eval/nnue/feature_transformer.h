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

struct KeyDelta {
    std::array<int16_t, 2> sub;
    std::array<int16_t, 2> add;
    uint8_t nsub = 0, nadd = 0;
};

template <typename Acc, typename ScalarWeight = typename Acc::ScalarType> struct alignas(64) FeatureTransformer {
    using Accumulator = Acc;
    static_assert(HasKey<Accumulator>, "Accumulator must provide static int key(Feature)");
    static_assert(Accumulator::WHITE_RELATIVE, "STM relative not implemented");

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

    void reset(Accumulator &acc) { acc.output = biases; }

    void set_high(Accumulator &acc, int feat_key) { acc.output += weights.row(feat_key).transpose(); }

    void refresh(Accumulator &acc, const Board &board) const {
        std::vector<Feature> features = gather_features(board);
        acc.output = biases;
        for (Feature feature : features) {
            const int key = Accumulator::key(feature);
            acc.output += weights.row(key).transpose().template cast<ScalarAcc>();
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

    void update(const Accumulator &acc_old, Accumulator &acc_new, const KeyDelta kd) const { apply_delta(acc_old.output, acc_new.output, kd); }

    /**
     * @brief Prefetches the weight rows touched by this move so the later update() hits cache.
     */
    void prefetch(const KeyDelta &kd) const {
        constexpr size_t row_bytes = size_t(output_size) * sizeof(ScalarWeight);
        constexpr size_t row_lines = (row_bytes + 63) / 64;
        constexpr size_t PREFETCH_LINES = row_lines < 2 ? row_lines : 2; // To tune: 1, 2, or row_lines

        const auto prefetch_row = [this](int16_t key) {
            const char *row = reinterpret_cast<const char *>(weights.data() + size_t(key) * output_size);
            for (size_t i = 0; i < PREFETCH_LINES; ++i)
                __builtin_prefetch(row + i * 64, /*rw=*/0, /*locality=*/3);
        };

        for (uint8_t i = 0; i < kd.nsub; ++i)
            prefetch_row(kd.sub[i]);
        for (uint8_t i = 0; i < kd.nadd; ++i)
            prefetch_row(kd.add[i]);
    }

  private:
    template <typename DstVec, typename SrcVec> void apply_delta(const SrcVec &src, DstVec &dst, const KeyDelta kd) const {
        const auto row = [&](const int16_t key) { return weights.row(key).template cast<ScalarAcc>().transpose(); };
        const auto &s = kd.sub;
        const auto &a = kd.add;

        if (kd.nsub == 1 && kd.nadd == 1) [[likely]] {
            dst = src - row(s[0]) + row(a[0]); // quiet move / promotion
        } else if (kd.nsub == 2 && kd.nadd == 1) {
            dst = src - row(s[0]) - row(s[1]) + row(a[0]); // capture
        } else if (kd.nsub == 2 && kd.nadd == 2) {
            dst = src - row(s[0]) - row(s[1]) + row(a[0]) + row(a[1]); // castling
        } else [[unlikely]] {
            dst = src; // null move
        }
    }
};

} // namespace Eval::NNUE