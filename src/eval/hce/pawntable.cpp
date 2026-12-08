#include "eval/hce/pawntable.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <sys/mman.h>
PawnTable::PawnTable(int desired_size_MB) {
    constexpr size_t HUGE_PAGE = size_t(2) << 20; // 2 MB

    size_t num_entries = size_t(desired_size_MB) * 1024 * 1024 / entry_size;

    // round up to the next power of two
    int numbits = 0;
    while ((size_t(1) << numbits) < num_entries)
        numbits++;

    table_size = size_t(1) << numbits;
    mask = table_size - 1; // lowest nbits set high.

    // bytes, rounded up to a multiple of 2 MB (aligned_alloc requires this)
    arr_bytes = (table_size * entry_size + HUGE_PAGE - 1) & ~(HUGE_PAGE - 1);

    arr = static_cast<PawnEntry *>(std::aligned_alloc(HUGE_PAGE, arr_bytes));
    if (!arr)
        throw std::bad_alloc();

#if defined(MADV_HUGEPAGE)
    if (madvise(arr, arr_bytes, MADV_HUGEPAGE) != 0 && errno != EINVAL) {
        std::cerr << "madvise(MADV_HUGEPAGE) warning: " << std::strerror(errno) << '\n';
    }
#endif

    table_size_MB = table_size * entry_size / (1024 * 1024);
    clear(); // memset touches every page
}

void PawnTable::store(uint64_t hash, int16_t mg, int16_t eg, OpenFiles of) {
    uint64_t h = (hash >> PawnEntry::shift_hash);
    size_t key = get_key(hash);
    arr[key] = {static_cast<uint32_t>(h), mg, eg, true, of};
}

std::optional<PawnEntry> PawnTable::get(uint64_t hash) {
    size_t key = get_key(hash);
    uint32_t shifted = static_cast<uint32_t>(hash >> PawnEntry::shift_hash);
    PawnEntry entry = arr[key];
    if (entry.is_valid() && entry.hash == shifted) {
        return std::make_optional(std::move(entry));
    }
    return std::nullopt;
}

void PawnTable::clear() { std::memset(arr, 0, arr_bytes); }
PawnTable::~PawnTable() { std::free(arr); }
