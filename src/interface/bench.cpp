// Copyright 2025 Filip Agert
#include "interface/bench.h"
#include "info.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <optional>
#include <thread>

namespace {

constexpr std::array<const char *, 10> kBenchFens = {
    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 10",
    "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
    "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
    "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
    "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
    "2kr3r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/2KR3R w - - 0 10",
    "3rk2r/1pp2ppp/p1n2n2/2b1p3/4P3/2N2N2/PPP2PPP/R1B1K2R w KQk - 0 1",
    "1r2k2r/2p1bppp/p2p1n2/4p3/4P3/2N2N2/PPP1BPPP/R2K3R w KQk - 0 1",
    "6k1/5ppp/8/8/8/8/5PPP/6K1 w - - 0 1",
};

// Replace with your Engine's node counter getter/field.
long long get_nodes(Engine &engine) {
    InfoMsg last;
    while (!engine.info_queue_empty()) {
        last = engine.info_queue_front();
        engine.info_queue_pop();
    }
    return last.nodes;
}

} // namespace

void run_bench(Engine &engine) {

    const std::optional<int> depth = 10;
    const std::optional<long> nodes = std::nullopt;
    const bool ponder = false;
    const bool assign_worker = false;

    TimeControl rem_time = TimeControl({
        .wtime = 0,
        .btime = 0,
        .winc = 0,
        .binc = 0,
        .ponder = ponder,
        .infinite = depth.has_value() || nodes.has_value(),
        .movetime = std::nullopt,
    });

    long long total_nodes = 0;
    const auto start = std::chrono::steady_clock::now();

    for (const char *fen : kBenchFens) {
        bool success = engine.set_fen(fen);
        if (!success) {
            std::cerr << "Failed to set FEN: " << fen << std::endl;
            continue;
        }

        engine.search_finished = false;
        engine.start_thinking(rem_time, depth, rem_time.ponder, nodes, assign_worker);

        while (!engine.search_finished) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        total_nodes += get_nodes(engine);
    }

    const auto end = std::chrono::steady_clock::now();
    const double elapsed = std::max(0.001, std::chrono::duration<double>(end - start).count());
    const long long nps = static_cast<long long>(static_cast<double>(total_nodes) / elapsed);

    std::cout << total_nodes << " nodes " << nps << " nps" << std::endl;
}