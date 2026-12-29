// Copyright 2025 Filip Agert
#include "interface/engine.h"
#include "core/board.h"
#include "core/move.h"
#include "core/notation_interface.h"
#include "eval/eval.h"
#include "search/TT.h"
#include "search/time_manager.h"
#include "searcher.h"
#include "utils/config.h"
#include <climits> // For infinity
#include <cstdint>
#include <cstdio>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
Engine::Engine(ConfigSettings settings, SearchSettings search_settings, std::optional<std::reference_wrapper<Eval::Eval>> eval_, std::shared_ptr<Tables::EGTable> eg_table)
    : eval(eval_),eg_table(eg_table), settings_(settings), search_settings(search_settings), tt(settings.tt_size_mb), time_manager({STANDARD_TIME_BUFFER, STANDARD_TIME_FRAC}) {
    board.read_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    start_game();
}

void Engine::set_settings(ConfigSettings settings) {
    int old_tt_size = settings_.tt_size_mb;
    settings_ = settings;
    abort_search_and_wait();
    build_searcher();
    if (old_tt_size != settings_.tt_size_mb) {
        tt = TranspositionTable(settings.tt_size_mb);
    }
}
void Engine::set_settings(SearchSettings settings) {
    search_settings = settings;
    abort_search_and_wait();
    build_searcher();
}

bool Engine::set_fen(std::string FEN) {
    if (eval) {
        bool success = board.read_fen(FEN);
        (*eval).get().init(board);
        reset_state_stack();
        tt.reset_age();
        return success;
    }
    std::cerr << "Eval not initialized. Please load a network" << std::endl;
    return false;
}
void Engine::build_searcher() {
    if (eval) {
        auto on_info = [this](InfoMsg &&msg) { this->push_msg(std::move(msg)); };

        searcher = std::make_unique<Searcher>((*eval).get(),eg_table, tt, time_manager, stop_requested_, on_info, search_settings);
    } else {
        std::cerr << "Eval not initialized. Please load a network" << std::endl;
    }
}
void Engine::set_eval(Eval::Eval &new_eval) {
    abort_search_and_wait();
    eval = std::make_optional(std::ref(new_eval));
    if (eval.has_value())
        eval.value().get().init(board);
    build_searcher();
}
void Engine::start_game() {
    if (eval) {
        abort_search_and_wait();
        reset_state_stack();
        tt.clear();
        tt.reset_age();
        build_searcher();
        eval.value().get().reset();
    } else {
        std::cerr << "Eval not initialized. Please load a network" << std::endl;
    }
}

void Engine::abort_search_and_wait() {
    if (search_thread_.joinable()) {
        stop_requested_ = true;
        search_thread_.join();
        search_finished = true;
    }
    stop_requested_ = false;
}
void Engine::start_thinking(const TimeControl &tc, std::optional<int> depth, bool ponder, std::optional<long> nodes, bool assign_worker) {
    if (!eval)
        throw std::runtime_error("Eval not set!");

    abort_search_and_wait();
    last_result = std::nullopt;

    eval.value().get().init(board);
    search_finished = false;
    Limits limits = {tc, depth, nodes, ponder};

    time_manager.stop_and_join();
    time_manager.init_search(tc, board.get_turn_color() == Color::WHITE);
    auto run_search = [this, limits = limits]() {
        searcher->search(board, state_stack, limits);
        time_manager.stop_and_join();
        {
            std::lock_guard<std::mutex> lock(last_result_mutex);
            last_result = searcher->get_bestmove();
            last_result->shift_to_exact();
        }
        search_finished = true;
    };
    if (assign_worker) {
        search_thread_ = std::jthread(std::move(run_search));
    } else {
        run_search();
    }
}
void Engine::reset_state_stack() {
    state_stack.reset();
    uint64_t board_hash = Zobrist::instance().hash_board(board);
    state_stack.push({board_hash, board.get_num_pieces()});
}

InfoMsg Engine::info_queue_front() {
    std::lock_guard<std::mutex> lock(queue_mutex);
    return info_queue.front();
}
void Engine::info_queue_pop() {
    std::lock_guard<std::mutex> lock(queue_mutex);
    info_queue.pop();
}
bool Engine::info_queue_empty() {
    std::lock_guard<std::mutex> lock(queue_mutex);
    return info_queue.empty();
}

Move Engine::get_bestmove() const {
    std::lock_guard<std::mutex> lock(last_result_mutex);
    if (last_result && !(*last_result).pv.empty())
        return (*last_result).pv[0];
    return Move();
}
Move Engine::get_pondermove() const {
    std::lock_guard<std::mutex> lock(last_result_mutex);
    if (!last_result)
        return Move();
    const auto &r = *last_result;
    if (r.pv.size() > 1)
        return r.pv[1];
    if (r.previous_pv.size() > 1 && r.previous_pv[0] == r.pv[0])
        return r.previous_pv[1];
    return Move();
}
void Engine::push_msg(InfoMsg &&msg) {
    std::lock_guard<std::mutex> lock(queue_mutex);
    info_queue.push(std::move(msg));
}

void Engine::gui_make_move(Move move) {
    if (!eval)
        throw std::runtime_error("Eval not set!");
    assert(move.is_valid());
    RestoreMoveInfo info;
    if (board.get_turn_color() == Color::WHITE)
        info = board.do_move_no_flag<true>(move);
    else
        info = board.do_move_no_flag<false>(move);
    eval.value().get().push_move(info.delta, move, board);
    tt.increment_age();

    uint64_t state_hash = Zobrist::instance().hash_board(board);
    state_stack.push({state_hash, board.get_num_pieces()});
}
void Engine::set_startpos() { set_fen(NotationInterface::starting_FEN()); }

std::string Engine::get_fen() const { return board.fen_from_state(); }

void Engine::ponderhit() {
    if (searcher)
        searcher->ponderhit();
}

std::optional<std::reference_wrapper<Eval::Eval>> Engine::get_eval() { return eval; }