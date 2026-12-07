// Copyright 2026 Filip Agert
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

#include "eval/nnue/accumulator.h"
#include "eval/nnue/feature.h"
#include "nnue_loader/training_data_loader_internal.h"
#include "tools/load_binpack.h"

using namespace Eval::NNUE;

int main(int argc, char **argv) {
    if (argc < 2) {
        std::cerr << "Usage: " << argv[0] << " <path/to/file.binpack> [max_batches]\n";
        return 1;
    }

    const int max_batches = (argc >= 3) ? std::stoi(argv[2]) : 2;
    constexpr int kMaxActiveFeatures = 64;
    constexpr int batch_size = 16;

    int concurrency = 2;
    std::vector<std::string> files = {argv[1]};
    bool cyclic = false;

    auto skip_pred = make_skip_predicate(DataloaderSkipConfig{});
    auto entry_stream = training_data::open_sfen_input_file_parallel(concurrency, files, cyclic, skip_pred);

    APSAcc<int16_t, 256> acc;
    int batches_seen = 0;
    bool done = false;

    while (!done) {
        std::vector<binpack::TrainingDataEntry> entries;
        entries.reserve(batch_size);

        while (static_cast<int>(entries.size()) < batch_size) {
            auto next_entry = entry_stream->next();
            if (!next_entry) {
                done = true;
                break;
            }
            entries.push_back(*next_entry);
        }

        if (entries.empty()) {
            break;
        }

        const int num = static_cast<int>(entries.size());
        CustomBatch featurebatch(num, kMaxActiveFeatures);

        for (int i = 0; i < num; ++i) {
            const auto &entry = entries[i];
            std::string fen_str = entry.pos.fen();
            if (fen_str.empty()) {
                std::cerr << "Zero sized fen!\n";
                continue;
            }

            Board board(fen_str);
            const bool white_stm = (board.get_turn_color() == pieces::white);
            featurebatch.is_white[i] = white_stm ? 1 : 0;

            // Scores and results from TrainingDataEntry
            featurebatch.scores[i] = entry.score;
            featurebatch.scores[i] *= white_stm ? 1 : -1;
            featurebatch.outcomes[i] = entry.result;

            std::vector<Feature> features = gather_features(board);
            const int count = std::min<int>(static_cast<int>(features.size()), kMaxActiveFeatures);
            featurebatch.num_features[i] = count;

            int32_t *row = featurebatch.feature_indices + i * kMaxActiveFeatures;
            for (int f = 0; f < count; ++f) {
                row[f] = acc.key(features[f]);
            }

            std::cout << i << ": " << fen_str << " | stm=" << int(featurebatch.is_white[i]) << " | score=" << featurebatch.scores[i]
                      << " | outcome=" << featurebatch.outcomes[i] << " | n_feats=" << featurebatch.num_features[i]
                      << " | first_feat=" << (count > 0 ? row[0] : -1) << "\n";
        }
        std::cout << std::endl;

        ++batches_seen;
    }

    return 0;
}
