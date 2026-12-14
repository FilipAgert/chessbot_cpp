// Copyright 2025 Filip Agert
#include "search/TT.h"
#include "core/board.h"
#include "eval/eval.h"
#include <cassert>
#include <cstdlib>
#include <cstring>
#include <stack>
#include <stdexcept>
#include <sys/mman.h>
TranspositionTable::TranspositionTable(int desired_size_MB) {
    constexpr size_t HUGE_PAGE = size_t(2) << 20; // 2 MB

    size_t num_entries = size_t(desired_size_MB) * 1024 * 1024 / entry_size;

    // round up to the next power of two
    int numbits = 0;
    while ((size_t(1) << numbits) < num_entries)
        numbits++;

    if (!(numbits > TranspositionEntry::shift_hash))
        throw std::runtime_error("must have more bits in table than in the hash shift");

    table_size = size_t(1) << numbits;
    mask = table_size - 1; // lowest nbits set high.

    // bytes, rounded up to a multiple of 2 MB (aligned_alloc requires this)
    arr_bytes = (table_size * entry_size + HUGE_PAGE - 1) & ~(HUGE_PAGE - 1);

    arr = static_cast<TranspositionBucket *>(std::aligned_alloc(HUGE_PAGE, arr_bytes));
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

std::optional<TranspositionEntry> TranspositionTable::get(uint64_t hash) {
    size_t key = get_key(hash);
    TranspositionBucket &curr = arr[key];
    std::optional<TranspositionEntry> maybe;
    uint64_t shifted = hash >> TranspositionEntry::shift_hash;
    if (curr.depth_pref.nodetype != SearchNodeType::invalid && curr.depth_pref.hash == shifted) {
        hits++;
        maybe = std::make_optional(curr.depth_pref);
    } else if (curr.always_replace.hash == shifted && curr.always_replace.nodetype != SearchNodeType::invalid) {
        hits++;
        maybe = std::make_optional(curr.always_replace);
    } else {
        maybe = {};
        misses++;
        if ((curr.depth_pref.hash | curr.always_replace.hash) > 0) {
            collisions++;
        }
    }
    return maybe;
}
std::vector<Move> TranspositionTable::get_pv(Board &board, Move bestmove, int depth, StateStack &stack) {
    std::stack<RestoreMoveInfo> restore_stack;
    if (!bestmove.is_valid())
        return {};
    std::vector<Move> pv_line{bestmove};
    RestoreMoveInfo info = board.get_turn_color() == pieces::white ? board.do_move<true>(bestmove) : board.do_move<false>(bestmove);
    restore_stack.push(info);
    [[maybe_unused]] int pre_len = stack.len();
    stack.push({hasher.hash_board(board), board.get_num_pieces()});

    for (int i = 0; i < depth - 1; i++) {
        if (Eval::forced_draw_ply(board) || stack.atleast_num(stack.top(), 2))
            break;
        uint64_t hash = stack.top().hash;
        std::optional<TranspositionEntry> entry = get(hash);
        if (!entry || !entry->is_valid_move())
            break;

        const bool white = board.get_turn_color() == pieces::white;
        const Move m = entry->bestmove;
        bool is_legal = board.is_move_legal_expensive(m);
        if (!is_legal)
            break; // stale entry or hash collision: stop the PV here

        RestoreMoveInfo info = white ? board.do_move<true>(m) : board.do_move<false>(m);
        pv_line.push_back(m);
        restore_stack.push(info);
        stack.push({hasher.hash_board(board), board.get_num_pieces()});
    }

    for (int i = (int)pv_line.size() - 1; i >= 0; i--) {
        RestoreMoveInfo info = restore_stack.top();
        restore_stack.pop();
        stack.pop();
        board.undo_move(info, pv_line[i]);
    }
    assert(stack.len() == pre_len);
    return pv_line;
}
int TranspositionTable::load_factor() const { return writes > 0 ? (overwrites * 1000) / writes : 0; }

void TranspositionTable::clear() {
    std::memset(arr, 0, arr_bytes);
    // std::fill(arr.begin(), arr.end(),
    //           TranspositionBucket{TranspositionEntry{0, SearchNodeType::invalid, 0, 0, Move()}, TranspositionEntry{0, SearchNodeType::invalid, 0, 0,
    //           Move()}});
    writes = 0;
    overwrites = 0;
    hits = 0;       // how many times did we access the table and find the board inside?
    misses = 0;     // how many times did we access the table and not find the board?
    collisions = 0; // how many times did we have a hash collision?
    age = 0;
}

void TranspositionTable::store(uint64_t hash, Move bestmove, int eval, SearchNodeType nodetype, uint8_t depth) {
    uint64_t h = (hash >> TranspositionEntry::shift_hash);
    size_t key = get_key(hash);
    writes++;
    TranspositionBucket &bucket = arr[key];
    TranspositionEntry &dp = bucket.depth_pref;
    TranspositionEntry &ar = bucket.always_replace;
    bool dp_valid = dp.nodetype != SearchNodeType::invalid;
    bool ar_valid = ar.nodetype != SearchNodeType::invalid;
    // 1. Fill up buckets (Do not if same hash on both)
    // cases:
    // depth empty,  2 empty
    // depth full,   2 empty
    // depth full,   2 full
    if (!bestmove.is_valid()) {
        if (dp_valid && dp.hash == h && dp.bestmove.is_valid()) {
            bestmove = dp.bestmove;
        } else if (ar_valid && ar.hash == h && ar.bestmove.is_valid()) {
            bestmove = ar.bestmove;
        }
    }

    TranspositionEntry ne{h, nodetype, depth, eval, bestmove, age};
    // benchmark never demoting.
    if (dp_valid && dp.hash == h) {
        if (depth >= dp.depth) {
            dp = ne;
        }
        return; // deeper depth already exist for this state.
    }

    if (!dp_valid || (static_cast<uint16_t>(age) + depth) >= (static_cast<uint16_t>(dp.depth) + dp.age)) { // different board states => age matters.
        if (dp_valid) {
            if (ar_valid && ar.hash != dp.hash)
                overwrites++;
            ar = dp;
            // move into always replace slot.
        } else if (ar_valid && ar.hash == h) {
            ar.nodetype = SearchNodeType::invalid;
            // invalidate.
        }

        dp = ne;
    } else {
        if (ar_valid && ar.hash != h)
            overwrites++;
        ar = ne;
    }
}
void TranspositionTable::increment_age() { age++; }
void TranspositionTable::reset_age() { age = 0; }

TranspositionTable::~TranspositionTable() { std::free(arr); }

TranspositionTable::TranspositionTable(TranspositionTable &&other) noexcept
    : arr(other.arr), arr_bytes(other.arr_bytes), table_size(other.table_size), hasher(other.hasher), mask(other.mask), hits(other.hits), misses(other.misses),
      collisions(other.collisions), overwrites(other.overwrites), writes(other.writes), table_size_MB(other.table_size_MB), age(other.age) {
    other.arr = nullptr;
    other.arr_bytes = 0;
    other.table_size = 0;
    other.mask = 0;
    other.table_size_MB = 0;
}

TranspositionTable &TranspositionTable::operator=(TranspositionTable &&other) noexcept {
    if (this == &other) {
        return *this;
    }

    // Free the old buffer currently owned by *this (std::free(nullptr) is a no-op)
    std::free(arr);

    // Take ownership of other's allocation and state
    arr = other.arr;
    arr_bytes = other.arr_bytes;
    table_size = other.table_size;
    mask = other.mask;
    hits = other.hits;
    misses = other.misses;
    collisions = other.collisions;
    overwrites = other.overwrites;
    writes = other.writes;
    table_size_MB = other.table_size_MB;
    age = other.age;

    // Leave other safely empty so its destructor does not free the moved buffer
    other.arr = nullptr;
    other.arr_bytes = 0;
    other.table_size = 0;
    other.mask = 0;
    other.table_size_MB = 0;
    other.hits = 0;
    other.misses = 0;
    other.collisions = 0;
    other.overwrites = 0;
    other.writes = 0;
    other.age = 0;

    return *this;
}
