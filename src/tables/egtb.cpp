#include "tables/egtb.h"
#include "constants.h"
#include "types.h"

namespace Tables{
    bool EGTable::has_forced_win(Board&board) const{
        Color col = board.get_turn_color();
        bool king_checked =col == Color::WHITE ?  board.king_checked<true>() : board.king_checked<false>();
        std::array<Move, max_legal_moves> move_arr;
        int num_moves = col == Color::WHITE ? board.get_moves<full_search,true >(move_arr, king_checked) : board.get_moves<full_search,false>(move_arr, king_checked);

        bool has_forced = false;

        for (int i = 0; i < num_moves; i++){
            Move m = move_arr[i];

            auto restore = col == Color::WHITE ? board.do_move<true>(m) : board.do_move<false>(m);
            std::optional<Result> res = probe_res(board);
            col == Color::WHITE ? board.undo_move<true>(restore, m) : board.undo_move<false>(restore,m);
            
            if (res && *res != Result::DRAW){
                if (*res == Result::WHITE && col == Color::WHITE)
                    has_forced = true;
                else if (*res == Result::BLACK && col == Color::BLACK)
                    has_forced = true;
            }
            
        }
        return has_forced;
    }
}