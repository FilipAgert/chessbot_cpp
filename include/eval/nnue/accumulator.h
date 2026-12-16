#pragma once
#include "eval/nnue/feature.h"
#include "nnue/network_io.h"
#include <Eigen/Core>
namespace Eval::NNUE {

// absolute piece-square accumulator
template <typename Scalar, size_t N> struct APSAcc {
    static constexpr std::string_view name = "APSACC";
    static constexpr int NUM_FEATURES = 64 * 6 * 2;
    static constexpr int input_size = NUM_FEATURES;
    static constexpr int output_size = static_cast<int>(N);
    static constexpr bool WHITE_RELATIVE = true;

    using ScalarType = Scalar;
    using Vec = Eigen::Matrix<Scalar, output_size, 1>;
    using Output = Vec;
    using View = Eigen::Map<Vec>;
    using ConstView = Eigen::Map<const Vec>;

    Output output;

    static inline constexpr int key(Feature f) {
        constexpr int per_c = NUM_FEATURES / 2;
        assert(f.p.v >= 1 && f.p.v <= 6);
        return per_c * f.is_white + (f.p.v - 1) * 64 + f.sq.square;
    }
    APSAcc &operator=(const APSAcc &other) noexcept {
        if (this != &other) {
            output = other.output;
        }
        return *this;
    }
    bool operator==(const APSAcc &other) const noexcept { return output == other.output; }

    View stm_view(bool /*white_to_move*/) noexcept { return View(output.data()); }

    ConstView stm_view(bool /*white_to_move*/) const noexcept { return ConstView(output.data()); }

    static void write(NetworkWriter &writer) {
        writer.header(name);
        writer.value("WHITE_RELATIVE", static_cast<int>(WHITE_RELATIVE));
        writer.value("INPUT_SIZE", input_size);
        writer.value("OUTPUT_SIZE", output_size);
    }

    static void read(NetworkReader &reader) {
        reader.expect(name);
        reader.expect_value("WHITE_RELATIVE", static_cast<int>(WHITE_RELATIVE));
        reader.expect_value("INPUT_SIZE", input_size);
        reader.expect_value("OUTPUT_SIZE", output_size);
    }
};

template <typename Scalar, size_t N> struct RelAcc {
    // side to move relatice accumulator.
    static constexpr std::string_view name = "RELACC";
    static constexpr int NUM_FEATURES = 64 * 6 * 2;
    static constexpr int input_size = NUM_FEATURES;
    static constexpr int perspective_size = static_cast<int>(N);
    static constexpr int output_size = 2 * static_cast<int>(N);
    static constexpr bool WHITE_RELATIVE = false;

    using ScalarType = Scalar;
    using PerspectiveVec = Eigen::Matrix<Scalar, N, 1>;
    using CombinedVec = Eigen::Matrix<Scalar, output_size, 1>;
    using PerspectiveMap = Eigen::Map<PerspectiveVec>;
    using ConstPerspectiveMap = Eigen::Map<const PerspectiveVec>;
    using Output = Eigen::Map<CombinedVec>;
    using ConstOutput = Eigen::Map<const CombinedVec>;

    // Layout:
    //   [0 .. N)       : White perspective
    //   [N .. 2N)      : Black perspective
    //   [2N .. 3N)     : Scratch space for copying White when Black is side to move
    alignas(64) std::array<Scalar, 3 * N> storage{};
    Output output;

    RelAcc() noexcept : output(storage.data()) {}

    RelAcc(const RelAcc &other) noexcept : storage(other.storage), output(storage.data()) {}

    RelAcc &operator=(const RelAcc &other) noexcept {
        if (this != &other) {
            storage = other.storage;
            new (&output) Output(storage.data());
        }
        return *this;
    }

    RelAcc(RelAcc &&other) noexcept : storage(std::move(other.storage)), output(storage.data()) {}

    bool operator==(const RelAcc &other) const noexcept { return stm_view(true) == other.stm_view(true); }

    RelAcc &operator=(RelAcc &&other) noexcept {
        if (this != &other) {
            storage = std::move(other.storage);
            new (&output) Output(storage.data());
        }
        return *this;
    }

    template <bool white> static inline constexpr int key(Feature f) {
        constexpr int per_c = NUM_FEATURES / 2;
        assert(f.p.v >= 1 && f.p.v <= 6);
        bool is_ours = !(f.is_white ^ white);
        Square relsq = white ? f.sq : f.sq.other_perspective();
        return per_c * is_ours + (f.p.v - 1) * 64 + relsq.square;
    }

    PerspectiveMap white_view() noexcept { return PerspectiveMap(storage.data()); }
    ConstPerspectiveMap white_view() const noexcept { return ConstPerspectiveMap(storage.data()); }

    PerspectiveMap black_view() noexcept { return PerspectiveMap(storage.data() + N); }
    ConstPerspectiveMap black_view() const noexcept { return ConstPerspectiveMap(storage.data() + N); }

    // Returns a 2*N view ordered [stm, nstm]:
    // - White STM: [0 .. 2N) directly (zero copy)
    // - Black STM: copies [0 .. N) to [2N .. 3N), then returns [N .. 3N)
    ConstOutput stm_view(bool white_to_move) const noexcept {
        if (white_to_move) {
            return ConstOutput(storage.data());
        }
        auto *mutable_storage = const_cast<Scalar *>(storage.data());
        std::copy_n(storage.data(), N, mutable_storage + 2 * N);
        return ConstOutput(storage.data() + N);
    }

    Output stm_view(bool white_to_move) noexcept {
        if (white_to_move) {
            return Output(storage.data());
        }
        std::copy_n(storage.data(), N, storage.data() + 2 * N);
        return Output(storage.data() + N);
    }

    static void write(NetworkWriter &writer) {
        writer.header(name);
        writer.value("WHITE_RELATIVE", static_cast<int>(WHITE_RELATIVE));
        writer.value("INPUT_SIZE", input_size);
        writer.value("OUTPUT_SIZE", output_size);
    }

    static void read(NetworkReader &reader) {
        reader.expect(name);
        reader.expect_value("WHITE_RELATIVE", static_cast<int>(WHITE_RELATIVE));
        reader.expect_value("INPUT_SIZE", input_size);
        reader.expect_value("OUTPUT_SIZE", output_size);
    }
};
} // namespace Eval::NNUE