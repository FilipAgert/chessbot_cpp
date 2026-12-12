// Copyright 2026 Filip Agert
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/board.h"
#include "eval/nnue/accumulator.h"
#include "eval/nnue/feature.h"
#include "nnue_loader/lib/chess.h"
#include "nnue_loader/training_data_loader_internal.h"
#include "tools/position_filter.h"
using namespace Eval::NNUE;
struct CustomBatch {
    int size = 0;
    int max_active_features = 0;
    int *scores = nullptr;              // [size]
    int *outcomes = nullptr;            // [size]
    uint8_t *is_white = nullptr;        // [size]
    int32_t *feature_indices = nullptr; // [size * max_active_features], -1 padded
    int32_t *num_features = nullptr;    // [size], actual count per position

    CustomBatch() = default;

    CustomBatch(int batch_sz, int max_feats)
        : size(batch_sz), max_active_features(max_feats), scores(new int[batch_sz]{}), outcomes(new int[batch_sz]{}), is_white(new uint8_t[batch_sz]{}),
          feature_indices(new int32_t[batch_sz * max_feats]), num_features(new int32_t[batch_sz]{}) {
        std::fill_n(feature_indices, batch_sz * max_feats, int32_t{-1});
    }

    CustomBatch(const CustomBatch &) = delete;
    CustomBatch &operator=(const CustomBatch &) = delete;

    CustomBatch(CustomBatch &&other) noexcept
        : size(other.size), max_active_features(other.max_active_features), scores(other.scores), outcomes(other.outcomes), is_white(other.is_white),
          feature_indices(other.feature_indices), num_features(other.num_features) {
        other.size = 0;
        other.max_active_features = 0;
        other.scores = nullptr;
        other.outcomes = nullptr;
        other.is_white = nullptr;
        other.feature_indices = nullptr;
        other.num_features = nullptr;
    }

    CustomBatch &operator=(CustomBatch &&other) noexcept {
        if (this != &other) {
            delete[] scores;
            delete[] outcomes;
            delete[] is_white;
            delete[] feature_indices;
            delete[] num_features;

            size = other.size;
            max_active_features = other.max_active_features;
            scores = other.scores;
            outcomes = other.outcomes;
            is_white = other.is_white;
            feature_indices = other.feature_indices;
            num_features = other.num_features;

            other.size = 0;
            other.max_active_features = 0;
            other.scores = nullptr;
            other.outcomes = nullptr;
            other.is_white = nullptr;
            other.feature_indices = nullptr;
            other.num_features = nullptr;
        }
        return *this;
    }

    ~CustomBatch() {
        delete[] scores;
        delete[] outcomes;
        delete[] is_white;
        delete[] feature_indices;
        delete[] num_features;
    }
};

class BinpackLoader {
  public:
    using SkipPredicate = std::function<bool(const struct binpack::TrainingDataEntry &)>;

    BinpackLoader(std::vector<std::string> files, int max_batch_size, std::string_view feature_set = "APSAcc", int max_active_features = 64,
                  int concurrency = 2, bool cyclic = false, DataloaderIOConfig io_config = {})
        : m_files(std::move(files)), m_max_batch_size(max_batch_size), m_feature_set(feature_set), m_max_active_features(max_active_features),
          m_concurrency(concurrency), m_cyclic(cyclic), m_io_config(io_config) {
        open_stream();
    }

    void reset() {
        m_stream.reset();
        open_stream();
    }

    CustomBatch *next() {
        if (!m_stream || m_max_batch_size <= 0) {
            return nullptr;
        }

        struct PositionRecord {
            uint8_t is_white;
            int score;
            int outcome;
            std::vector<int32_t> keys;
        };

        std::vector<PositionRecord> collected;
        collected.reserve(static_cast<std::size_t>(m_max_batch_size));

        while (static_cast<int>(collected.size()) < m_max_batch_size) {
            auto next_entry = m_stream->next();
            if (!next_entry) {
                break;
            }

            const auto &entry = *next_entry;

            std::string fen_str = entry.pos.fen();
            if (fen_str.empty()) {
                continue;
            }
            // FILTERING
            if (entry.isCapturingMove())
                continue;
            if (entry.isInCheck())
                continue;
            if (entry.ply < 16)
                continue;
            if (std::abs(entry.score) > 10000)
                continue;
            if (entry.move.type == chess::MoveType::Promotion)
                continue;

            Board board(fen_str);
            const bool white_stm = (board.get_turn_color() == pieces::white);
            const int score = entry.score * (white_stm ? 1 : -1);
            const int outcome = entry.result;

            std::vector<Eval::NNUE::Feature> features = Eval::NNUE::gather_features(board);
            const int count = std::min<int>(static_cast<int>(features.size()), m_max_active_features);

            std::vector<int32_t> keys;
            keys.reserve(static_cast<std::size_t>(count));
            for (int f = 0; f < count; ++f) {
                keys.push_back(extract_feature_key(features[f]));
            }

            collected.push_back(PositionRecord{
                static_cast<uint8_t>(white_stm ? 1 : 0),
                score,
                outcome,
                std::move(keys),
            });
        }

        if (collected.empty()) {
            return nullptr;
        }

        const int actual_size = static_cast<int>(collected.size());
        auto *batch = new CustomBatch(actual_size, m_max_active_features);

        for (int i = 0; i < actual_size; ++i) {
            batch->is_white[i] = collected[i].is_white;
            batch->scores[i] = collected[i].score;
            batch->outcomes[i] = collected[i].outcome;

            const int count = static_cast<int>(collected[i].keys.size());
            batch->num_features[i] = count;

            int32_t *row = batch->feature_indices + static_cast<std::size_t>(i) * m_max_active_features;
            for (int f = 0; f < count; ++f) {
                row[f] = collected[i].keys[f];
            }
        }

        return batch;
    }

    std::string_view feature_set() const noexcept { return m_feature_set; }
    int max_batch_size() const noexcept { return m_max_batch_size; }

  private:
    void open_stream() {
        auto skip_pred = make_skip_predicate(DataloaderSkipConfig{});
        // Match the stream type returned by training_data::open_sfen_input_file_parallel
        m_stream = training_data::open_sfen_input_file_parallel(m_concurrency, m_files, m_cyclic, skip_pred);
    }

    int32_t extract_feature_key(const Eval::NNUE::Feature &feat) const {
        if (m_feature_set == "APSAcc") {
            return m_aps_acc.key(feat);
        }
        return m_aps_acc.key(feat);
    }

    std::vector<std::string> m_files;
    int m_max_batch_size;
    std::string m_feature_set;
    int m_max_active_features;
    int m_concurrency;
    bool m_cyclic;
    DataloaderIOConfig m_io_config;

    Eval::NNUE::APSAcc<int16_t, 256> m_aps_acc;
    decltype(training_data::open_sfen_input_file_parallel(2, std::vector<std::string>{}, false, make_skip_predicate(DataloaderSkipConfig{}))) m_stream;
};
extern "C" {

void *binpack_loader_create(const char *file_path, int max_batch_size, const char *feature_set, int max_active_features, int concurrency, bool cyclic);

CustomBatch *binpack_loader_next(void *loader_ptr);

void binpack_loader_reset(void *loader_ptr);

void binpack_loader_destroy(void *loader_ptr);

void custom_batch_destroy(CustomBatch *batch_ptr);
} // extern "C"
