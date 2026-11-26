#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
struct OpenFiles {
    uint8_t white;
    uint8_t black;
};
struct alignas(16) PawnEntry {
    uint32_t hash;
    int16_t mg = 0;
    int16_t eg : 15 = 0;
    bool valid : 1 = false;
    OpenFiles open_files;

    static constexpr int keep_hashbits = 32;
    static constexpr int shift_hash = 64 - keep_hashbits;

    inline bool is_valid() const { return valid; }
};
struct PawnTable {
  private:
    size_t arr_bytes = 0;
    size_t table_size = 0;

    uint64_t mask;

    int table_size_MB = 0;

    PawnEntry *arr = nullptr;

  public:
    static constexpr size_t entry_size = sizeof(PawnEntry);

    PawnTable(int desired_size_MB = 8);
    PawnTable(const PawnTable &) = delete;
    PawnTable &operator=(const PawnTable &) = delete;
    ~PawnTable();

    inline size_t get_key(uint64_t hash) { return hash & mask; }
    std::optional<PawnEntry> get(uint64_t hash);
    void clear();
    void store(uint64_t hash, int16_t mg, int16_t eg, OpenFiles of);

    inline void prefetch(uint64_t hash) { __builtin_prefetch(&arr[get_key(hash)], 0, 1); }
};