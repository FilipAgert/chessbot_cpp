// Copyright 2026 Filip Agert
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

#include "eval/nnue/accumulator.h"
#include "eval/nnue/feature.h"
#include "nnue_loader/training_data_loader_internal.h"

struct CustomBatch {
    int size = 0;
    int max_active_features = 0;        // e.g. 32 or 64
    int *scores = nullptr;              // [size]
    int *outcomes = nullptr;            // [size] (or float* for WDL)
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

using namespace Eval::NNUE;

int main(int argc, char **argv) {
    if (argc < 2) {
        std::cerr << "Usage: " << argv[0] << " <path/to/file.binpack> [max_batches]\n";
        return 1;
    }

    const int max_batches = (argc >= 3) ? std::stoi(argv[2]) : 2; // default: just 2 batches
    constexpr int kMaxActiveFeatures = 64;

    int concurrency = 2;
    std::vector<std::string> files = {argv[1]};
    int batch_size = 16;
    bool cyclic = false;

    auto skip_pred = make_skip_predicate(DataloaderSkipConfig{});
    FenBatchStream stream(concurrency, files, batch_size, cyclic, skip_pred);

    int batches_seen = 0;
    APSAcc<int16_t, 256> acc;

    while (FenBatch *batch = stream.next()) {
        const int num = batch->size();
        CustomBatch featurebatch(num, kMaxActiveFeatures);

        for (int i = 0; i < num; ++i) {
            Fen &fen = batch->get(i);
            std::string fen_str(fen.m_fen ? fen.m_fen : "");
            if (fen_str.size() == 0) {
                std::cerr << "Zero sized fen!" << std::endl;
                continue;
            }
            std::cout << fen_str << std::endl;
            Board board(fen_str);
            std::cout << "made it!\n";

            // Side-to-move from FEN (" w " -> white = 1, " b " -> white = 0);
            // adjust if your Board exposes side_to_move() / turn directly.
            featurebatch.is_white[i] = board.get_turn_color() == pieces::white;

            // FenBatch doesn't store score/result by default unless exposed on FenBatch/entry;
            // wire your score/result getters here if added to FenBatch.
            featurebatch.scores[i] = 0;
            featurebatch.outcomes[i] = 0;

            std::cout << "to gather\n";
            std::vector<Feature> features = gather_features(board);

            const int count = std::min<int>(static_cast<int>(features.size()), kMaxActiveFeatures);
            featurebatch.num_features[i] = count;

            int32_t *row = featurebatch.feature_indices + i * kMaxActiveFeatures;
            for (int f = 0; f < count; ++f) {
                // Replace `features[f]` with `features[f].index` / `features[f].id` if Feature is a struct

                row[f] = acc.key(features[f]);
            }

            std::cout << i << ": " << fen_str << " | stm=" << int(featurebatch.is_white[i]) << " | n_feats=" << featurebatch.num_features[i]
                      << " | first_feat=" << (count > 0 ? row[0] : -1) << "\n";
        }
        std::cout << std::endl;

        delete batch;

        if (++batches_seen >= max_batches) {
            break;
        }
    }

    return 0;
}
