#pragma once
#include "eval/nnue/feature.h"
#include "nnue/network_io.h"
#include <Eigen/Core>
namespace Eval::NNUE {

// absolute piece-square accumulator
template <typename Scalar, size_t N> struct alignas(64) APSAcc {
    static constexpr std::string_view name = "APSACC";
    static constexpr int NUM_FEATURES = 64 * 6 * 2;
    static constexpr int input_size = NUM_FEATURES;
    static constexpr int output_size = static_cast<int>(N);
    static constexpr bool WHITE_RELATIVE = true;
    static constexpr size_t byte_size = sizeof(Scalar) * output_size;

    using ScalarType = Scalar;
    using Vec = Eigen::Matrix<Scalar, output_size, 1>;
    using Output = Vec;
    using View = Eigen::Map<Vec, Eigen::Aligned64>;
    using ConstView = Eigen::Map<const Vec, Eigen::Aligned64>;

    alignas(64) Output output;
    template <size_t Lines = 2> inline void prefetch_write() const noexcept {
        const char *p = reinterpret_cast<const char *>(output.data());
        constexpr size_t total_lines = (byte_size + 63) / 64;
        constexpr size_t n = Lines < total_lines ? Lines : total_lines;
        for (size_t i = 0; i < n; ++i)
            __builtin_prefetch(p + i * 64, /*rw=*/1, /*locality=*/3);
    }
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

template <typename Scalar, size_t N> struct alignas(64) RelAcc {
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
    static_assert(N > 0);
    // this static assert in order to have Aligned64 for black_view / stm_view(false);
    static_assert((N * sizeof(Scalar)) % 64 == 0, "Perspective size must be a multiple of 64 bytes for Aligned64");
    using PerspectiveMap = Eigen::Map<PerspectiveVec, Eigen::Aligned64>;
    using ConstPerspectiveMap = Eigen::Map<const PerspectiveVec, Eigen::Aligned64>;
    using Output = Eigen::Map<CombinedVec, Eigen::Aligned64>;
    using ConstOutput = Eigen::Map<const CombinedVec, Eigen::Aligned64>;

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
            output = Output(storage.data());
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