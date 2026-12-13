#include "interface/uci_interface.h"
#include "interface/engine.h"
#include "search/time_manager.h"
#include "searcher.h"
#include "tools/movegen_benchmark.h"
#include "utils/config.h"
#include "utils/exceptions.h"
#include "utils/str.h"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>

void UCIInterface::process_uci_command(ConfigSettings settings) {
    UCIInterface::uci_response("id name " + ID_name);
    UCIInterface::uci_response("id author " + ID_author);
    UCIInterface::uci_response("option name Ponder type check default true");
    UCIInterface::uci_response("uciok");
}

void UCIInterface::process_setoption_command(std::string command, ConfigSettings &settings, SearchSettings &search_settings) {
    auto name_pos = command.find("name ");
    auto value_pos = command.find(" value ");
    if (name_pos == std::string::npos || value_pos == std::string::npos) {
        return;
    }

    std::string_view name = Utils::trim(command.substr(name_pos + 5, value_pos - (name_pos + 5)));
    std::string_view value = Utils::trim(command.substr(value_pos + 6));
    if (name == "Ponder") {
        settings.should_ponder = (value == "true");
    }
}
void UCIInterface::process_isready_command() { UCIInterface::uci_response("readyok"); }
void UCIInterface::process_quit_command() {
    UCIInterface::uci_response("Exiting...");
    engine.abort_search_and_wait(); // quit the game thread.
}

void UCIInterface::process_new_game_command() { engine.start_game(); }
void UCIInterface::send_info_msg(InfoMsg msg) {
    std::vector<std::string> parts = {"info"};

    if (msg.string.size() > 0) { // custom string should only print this
        parts.push_back("string " + msg.string);
    } else {
        parts.push_back("depth " + std::to_string(msg.depth));
        if (msg.seldepth > msg.depth) { // quiesence search.
            parts.push_back("seldepth " + std::to_string(msg.seldepth));
        }
        std::optional<int> moves_to_mate = Eval::moves_to_mate(msg.score);
        if (moves_to_mate) {
            parts.push_back("score mate " + std::to_string(moves_to_mate.value()));
        } else {
            parts.push_back("score cp " + std::to_string(msg.score));
        }
        parts.push_back("time " + std::to_string(msg.time));
        parts.push_back("nodes " + std::to_string(msg.nodes));

        if (msg.time > 0) {
            int64_t knps = (msg.nodes * 1000) / msg.time;
            parts.push_back("nps " + std::to_string(knps));
        }

        parts.push_back("hashfull " + std::to_string(msg.hashfill));
        if (!msg.pv.empty()) {
            std::string str_pv = "pv";
            for (const auto &m : msg.pv) {
                str_pv.append(" " + m.toString());
            }
            parts.push_back(str_pv);
        }
#ifndef NDEBUG
        if (msg.reduction_times > 0) {
            parts.push_back("red cnt " + std::to_string(msg.reduction_times));
            parts.push_back("avg " + std::to_string(msg.reduction_average));
            parts.push_back("research % " + std::to_string(100 * msg.reduction_research));
        }
#endif
    }

    std::string final_str = Utils::join(parts, ' ');

    UCIInterface::uci_response(final_str);
}
void UCIInterface::send_info_if_has() {
    for (; !engine.info_queue_empty(); engine.info_queue_pop()) {
        InfoMsg info = engine.info_queue_front();
        UCIInterface::send_info_msg(info);
    }
}
void UCIInterface::process_go_command(std::string command, bool assign_worker) {
    // Initialize board:
    if (debug_mode)
        UCIInterface::uci_response("Processing go command: " + command);
    int wtime, btime, winc, binc;
    std::optional<int> movetime = std::nullopt;
    std::optional<int> depth;
    std::optional<long> nodes;
    wtime = btime = STANDARD_TIME;
    winc = binc = STANDARD_TINC;
    auto parts = Utils::split(command, ' ');
    bool ponder = false;
    if (parts.size() > 0) {
        if (parts[0] == "perft") {
            if (parts.size() < 3) {
                UCIInterface::uci_response("A perft command must have the structure go perft <depth> <print_depth>");
                return;
            }

            std::string int_token = parts[1];
            int depth;
            int print_depth;
            try {
                depth = std::stoi(int_token);
                print_depth = std::stoi(parts[2]);
            } catch (const ::std::exception &e) {
                UCIInterface::uci_response("Error: \"perft\" command should be followed by an integer but found: " + int_token);
                return;
            }
            int nodes = movegen_benchmark::gen_num_moves(engine.get_board(), depth, print_depth);
            std::string nodes_searched = std::to_string(nodes);
            UCIInterface::uci_response("\nNodes searched: " + nodes_searched);
            return;
        } else {

            // Process wtime <> btime <> winc <> binc<>
            // also process depth.
            // Alterantively infinite
            size_t idx = 0;
            while (idx < parts.size()) {
                std::string token = parts[idx];
                std::optional<int> oint;
                if (token == "depth") {
                    oint = Utils::try_process_int(parts[idx + 1]);
                    if (oint) {
                        depth = oint.value();
                        idx++;
                    }

                } else if (token == "wtime") {
                    oint = Utils::try_process_int(parts[idx + 1]);
                    if (oint) {
                        wtime = oint.value();
                        idx++;
                    }
                } else if (token == "btime") {
                    oint = Utils::try_process_int(parts[idx + 1]);
                    if (oint) {
                        btime = oint.value();
                        idx++;
                    }

                } else if (token == "binc") {
                    oint = Utils::try_process_int(parts[idx + 1]);
                    if (oint) {
                        binc = oint.value();
                        idx++;
                    }
                } else if (token == "winc") {
                    oint = Utils::try_process_int(parts[idx + 1]);
                    if (oint) {
                        winc = oint.value();
                        idx++;
                    }

                } else if (token == "nodes") {
                    nodes = Utils::try_process_long(parts[idx + 1]);
                }

                else if (token == "movetime") {
                    movetime = Utils::try_process_int(parts[idx + 1]);
                    if (!movetime) {
                        throw std::runtime_error("Got token movetime but could not process time.");
                    }
                } else if (token == "infinite") {
                    NotImplemented("Infinite time control is not implemented yet"); // TODO: Implement.
                } else if (token == "ponder") {
                    ponder = true;
                }
                idx++;
            }
        }
    }
    if (depth && nodes)
        throw std::runtime_error("Both nodes and depth cannot be set");
    TimeControl rem_time = TimeControl({.wtime = wtime,
                                        .btime = btime,
                                        .winc = winc,
                                        .binc = binc,
                                        .ponder = ponder,
                                        .infinite = depth.has_value() || nodes.has_value(),
                                        .movetime = movetime});
    engine.start_thinking(rem_time, depth, rem_time.ponder, nodes, assign_worker); // Enter ponder loop
    // UCIInterface::send_info_if_has();
    // UCIInterface::send_bestmove();
}

void UCIInterface::process_position_command(std::string command) {
    // Example: "position startpos moves e2e4 e7e5"
    // Initialize board:
    engine.abort_search_and_wait();
    size_t pos = 0;
    while (pos < command.size()) {
        while (pos < command.size() && command[pos] == ' ')
            pos++;

        if (pos >= command.size())
            break;

        size_t start = pos;
        while (pos < command.size() && command[pos] != ' ')
            pos++;

        std::string token = command.substr(start, pos - start);
        if (token == "startpos") {
            engine.set_fen(NotationInterface::starting_FEN());
        } else if (token == "moves") {
        } else if (token == "fen") {
            while (pos < command.size() && command[pos] != ' ') // Start of fen
                pos++;
            start = pos + 1;
            while (pos < command.size() && command[pos] == ' ') // end of fen.
                pos++;
            while (pos < command.size() && command[pos] != ' ') // start col
                pos++;
            while (pos < command.size() && command[pos] == ' ') // end col
                pos++;
            while (pos < command.size() && command[pos] != ' ') // start cast
                pos++;
            while (pos < command.size() && command[pos] == ' ') // end cast
                pos++;
            while (pos < command.size() && command[pos] != ' ') // start ply
                pos++;
            while (pos < command.size() && command[pos] == ' ') // end ply
                pos++;
            while (pos < command.size() && command[pos] != ' ') // start move
                pos++;
            while (pos < command.size() && command[pos] == ' ') // end move
                pos++;
            while (pos < command.size() && command[pos] != ' ') // start move
                pos++;
            while (pos < command.size() && command[pos] == ' ') // end move
                pos++;
            while (pos < command.size() && command[pos] != ' ') // start move
                pos++;
            UCIInterface::process_fen_command(command.substr(start, pos - start + 1));
        } else {
            try {
                Move move = Move(token);
                engine.gui_make_move(move);
                if (debug_mode)
                    UCIInterface::uci_response("Move processed: " + move.toString()); // Informative
            } catch (const std::exception &e) {
                UCIInterface::uci_response("Error processing token as move: " + token);
                // If we hit an invalid move/token, we should likely stop.
                break;
            }
        }
    }
}

void UCIInterface::process_ponderhit_command() { engine.ponderhit(); }
void UCIInterface::send_bestmove(bool pondering) {
    Move bestmove = engine.get_bestmove();
    assert(bestmove.is_valid());
    if (!bestmove.is_valid() || !engine.get_board().is_move_legal_expensive(bestmove)) {
        throw std::runtime_error("Invalid move!" + bestmove.toString());
    }
    Move pondermove = engine.get_pondermove();
    if (pondering && pondermove.is_valid()) {
        UCIInterface::uci_response("bestmove " + bestmove.toString() + " ponder " + pondermove.toString());
    } else {
        UCIInterface::uci_response("bestmove " + bestmove.toString());
    }
}

void UCIInterface::process_d_command(Eval::Eval &eval) {
    engine.display_board();
    UCIInterface::uci_response(engine.get_fen());
    Board board = engine.get_board();
    int evaluation = eval.evaluate(board);
    evaluation *= board.get_turn_color() == pieces::white ? 1 : -1;
    UCIInterface::uci_response("Board evaluation (0 depth): " + std::to_string(evaluation));
}
void UCIInterface::process_bench_command(std::string command, Eval::Eval &evaluator) {
    // Should be structured like:
    // <fentype> <depth> <eval>
    std::vector<std::string> parts = Utils::split(command, ' ');
    int depthloc = 1;
    bool eval = false;
    if (parts.size() == 7 || parts.size() == 8) {
        std::vector<std::string> fenparts = parts;
        int fenl = 6;
        for (int i = 0; i < fenl; i++)
            fenparts[i] = parts[i];
        depthloc = fenl;
        std::string fen = Utils::join(fenparts, ' ');
        engine.set_fen(fen);
        if (parts.size() == 8)
            eval = true;
    } else if (parts.size() == 3 || parts.size() == 2) {
        if (parts[0] == "current") {
        } else if (parts[0] == "default") {
            engine.set_startpos();
        } else {
            UCIInterface::uci_response("fentype must be one of: current, default, or a literal <fen> string ");
            return;
        }
        if (parts.size() == 3)
            eval = true;
    } else {
        UCIInterface::uci_response("Invalid bench command structure. Must be <fentype> <depth> <eval>.");
        return;
    }

    int depth = std::stoi(parts[depthloc]);
    // int threads = std::stoi(parts[depthloc + 1]);
    UCIInterface::uci_response("Generating moves to depth: " + std::to_string(depth));
    auto start = std::chrono::high_resolution_clock::now();
    int64_t nummoves = movegen_benchmark::gen_num_moves(engine.get_board(), depth, -1, eval ? std::make_optional(std::ref(evaluator)) : std::nullopt);
    auto stop = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(stop - start);
    UCIInterface::uci_response(std::to_string(nummoves) + " nodes found at this depth.");
    UCIInterface::uci_response("Time taken: " + std::to_string(duration.count()) + " ms.");
    int64_t mps = (1000 * nummoves / duration.count());
    UCIInterface::uci_response("Nodes per second: " + std::to_string(mps));
}

void UCIInterface::process_fen_command(std::string command) {
    UCIInterface::uci_response("Processing FEN command: " + command);
    bool success = engine.set_fen(command);
    if (!success)
        UCIInterface::uci_response("Invalid FEN command: " + command);
    UCIInterface::uci_response("FEN command processed.");
}

void UCIInterface::uci_response(std::string response) { std::cout << response << std::endl; }

void UCIInterface::process_self_command(Eval::Eval &eval, std::string command) {
    std::string fen = engine.get_fen();
    std::vector<std::string> parts = Utils::split(command, ' ');
    if (parts.size() == 0) {
        UCIInterface::uci_response("Correct syntax is self <nmoves>");
        return;
    }
    int nummoves = std::stoi(parts[0]);
    std::string comm = fen + " moves";
    for (int i = 0; i < nummoves; i++) {
        process_go_command("wtime 1000 btime 1000 winc 0 binc 0", false);
        Move bestmove = engine.get_bestmove();
        if (bestmove.is_valid() && engine.get_board().is_move_legal_expensive(bestmove))
            comm.append(" " + bestmove.toString());
        else if (!engine.get_board().is_move_legal_expensive((bestmove))) {

            std::cout << "Bestmove sent was not legal: " << bestmove.toString() << std::endl;
            comm = fen + " moves";
        } else {
            // game over: restart
            comm = fen + " moves";
        }
        uci_response("I received command: position startpos fen " + comm);
        process_position_command("fen " + comm);
        process_d_command(eval);
    }
}

void UCIInterface::process_stop_command() { engine.abort_search_and_wait(); }