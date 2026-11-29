// Copyright 2025 Filip Agert
#include "tools/movegen_benchmark.h"
#include "core/board.h"
#include "core/move.h"
#include "countermove_history.h"
#include "eval/eval.h"
#include "killers.h"
#include "moveorder.h"
#include "utils/constants.h"
#include <functional>
#include <iostream>
#include <string>
int movegen_benchmark::gen_num_moves(std::string FEN, int depth, int print_depth, std::optional<std::reference_wrapper<Eval::Eval>> eval) {
    Board board;
    bool success = board.read_fen(FEN);
    if (!success) {
        std::cerr << "There was an error reading the FEN. Exiting." << std::endl;
        exit(EXIT_FAILURE);
    }
    return gen_num_moves(board, depth, print_depth, eval);
}
int movegen_benchmark::gen_num_moves(Board state, int depth, int print_depth, std::optional<std::reference_wrapper<Eval::Eval>> eval) {
    bool is_white = state.get_turn_color() == pieces::white;
    if (is_white)
        return recurse_moves<true>(state, print_depth, 1, depth, eval);
    else
        return recurse_moves<false>(state, print_depth, 1, depth, eval);
}
const static History history;
const static CounterMoveHistory hst;
const static Move prevmove;
static std::array<MoveOrder::MoveScore, max_legal_moves> scores_work;
std::array<std::array<Move, max_legal_moves>, 32> movegen_benchmark::move_arr;
static KillerMoves killers_work;
template <bool is_white>
int movegen_benchmark::recurse_moves(Board &state, int print_depth, int curr_depth, int to_depth, std::optional<std::reference_wrapper<Eval::Eval>> eval) {
    if (eval)
        int e = eval.value().get().evaluate(state);
    bool checked = state.king_checked<is_white>();
    if (curr_depth == to_depth)
        return state.get_moves<full_search, is_white>(movegen_benchmark::move_arr[curr_depth], checked);
    MoveOrder::MoveGenContext ctx(movegen_benchmark::move_arr[curr_depth], scores_work, state, std::nullopt, killers_work, hst, prevmove, history, checked);
    long bla;
    MoveOrder::MovePicker<is_white> picker(std::move(ctx), bla);
    long total_moves = 0;
    while (auto picked = picker.template next<false>(true)) {
        Move move = picked->second.move;
        RestoreMoveInfo info = state.do_move<is_white>(move);

        if (eval)
            eval.value().get().push_move(info.delta, move, state);
        long this_move_nbr = recurse_moves<!is_white>(state, print_depth, curr_depth + 1, to_depth, eval);
        if (curr_depth <= print_depth) {
            for (int j = 0; j < curr_depth; j++)
                std::cout << "    "; // indent by depth
            std::cout << move.toString() << ": " << this_move_nbr << "\n";
        }
        total_moves += this_move_nbr;
        if (eval)
            eval.value().get().pop_move(move, state);
        state.undo_move<is_white>(info, move);
    }
    return total_moves + picker.processed_count();
}
