// Copyright 2026 Filip Agert
#include "tools/load_binpack.h"
#include <string>
#include <vector>

void *binpack_loader_create(const char *file_path, int max_batch_size, const char *feature_set, int max_active_features, int concurrency, bool cyclic) {
    try {
        std::vector<std::string> files = {file_path ? file_path : ""};
        std::string_view fs = feature_set ? std::string_view(feature_set) : std::string_view("APSAcc");
        return new BinpackLoader(std::move(files), max_batch_size, fs, max_active_features, concurrency, cyclic);
    } catch (...) {
        return nullptr;
    }
}

CustomBatch *binpack_loader_next(void *loader_ptr) {
    if (!loader_ptr)
        return nullptr;
    try {
        auto *loader = static_cast<BinpackLoader *>(loader_ptr);
        return loader->next();
    } catch (...) {
        return nullptr;
    }
}

void binpack_loader_reset(void *loader_ptr) {
    if (!loader_ptr)
        return;
    auto *loader = static_cast<BinpackLoader *>(loader_ptr);
    loader->reset();
}

void binpack_loader_destroy(void *loader_ptr) {
    delete static_cast<BinpackLoader *>(loader_ptr); // calls ~BinpackLoader()
}

void custom_batch_destroy(CustomBatch *batch_ptr) {
    delete batch_ptr; // calls ~CustomBatch() and frees its arrays
}
