#include "eval/interior_node_detection.h"
#include "bitboard.h"
#include "movegen.h"
namespace Eval{
    bool insufficient_mating_material(const Board &board) {
    int black_num_pieces = board.get_num_pieces<false>();
    int white_num_pieces = board.get_num_pieces<true>();
    if (black_num_pieces > 2 || white_num_pieces > 2)
        return false;
    // K vs K is drawn
    // K + B vs K is drawn
    // K + N vs K is drawn
    // K + B vs K + B is drawn if both bishop are same color.
    if (black_num_pieces == white_num_pieces) {
        if (black_num_pieces == 1)
            return true;

        // 2 pieces each: check if both are same color bishops
        BB wbishop = board.get_piece_bb<true>(PieceType::BISHOP);
        BB bbishop = board.get_piece_bb<false>(PieceType::BISHOP);
        // if both are on white squares (or neither) we have a forced draw.
        BB both = wbishop | bbishop;
        if (wbishop == 0 | bbishop == 0)
            return false;
        return BitBoard::bitcount(both & masks::white_squares) % 2 == 0;
    } else {
        // one has 1 one has 2
        // drawn if the second piece is a bishop or knight.
        if (white_num_pieces == 1) {
            return (board.get_piece_bb<false>(PieceType::BISHOP) | board.get_piece_bb<false>(PieceType::KNIGHT)) > 0;
        }
        return (board.get_piece_bb<true>(PieceType::BISHOP) | board.get_piece_bb<true>(PieceType::KNIGHT)) > 0;
    }
}

inline BB white_rams(BB w_pawns, BB b_pawns){
    return (b_pawns >> 8) & w_pawns;
}
inline BB black_rams(BB w_pawns, BB b_pawns){
    return b_pawns & (w_pawns << 8);
}
// we want blockage function to:
// maybe miss blockages, but NEVER give blockage to non-blocked position.
bool blockage(const Board& board, bool is_white){
    // first: is it a pawn endgame?
    uint8_t piece_cnt = board.get_piece_cnt();
    BB wpawns = board.get_piece_bb<true>(PieceType::PAWN);
    BB bpawns = board.get_piece_bb<false>(PieceType::PAWN);
    
    if (piece_cnt - 2 != BitBoard::bitcount(wpawns | bpawns))
        return false;
    // number of wpawns + pawns + 2 = number of pieces: K + pawn vs K + pawn endgame
    BB wking = board.get_piece_bb<true>(PieceType::KING);
    BB bking = board.get_piece_bb<false>(PieceType::KING);
    if (!is_white){
        BB tmp = bpawns;
        bpawns = BitBoard::flip_180(wpawns);
        wpawns = BitBoard::flip_180(tmp);
        tmp = bking;
        bking = BitBoard::flip_180(wking);
        wking = BitBoard::flip_180(tmp);
    }
    BB w_rams = white_rams(wpawns, bpawns);
    if (BitBoard::bitcount(w_rams) < 3)
        return false;
    // at least 3 rams present.
    // if white can capture any of the rams, return false.
    BB b_rams = w_rams << 8;
    if (b_rams & movegen::pawn_atk_bb<true>(wpawns))
        return false;
    // TODO: make check in loop as may be overly restrictive.
    // may mark non-blocked to actually blocked.
    // this is because even if a ram is removed, it may not unblock the position.
    // algorithm: fill push all white pawns forward push. if they can capture any of the rams from there, position is not blocked.
    BB forward_pushed_pawns = BitBoard::bitscan_forward(wpawns, b_rams);
    if (b_rams & movegen::pawn_atk_bb<true>(forward_pushed_pawns))
        return false; 

    auto make_fence = [](BB w_rams, BB wpawns, BB bpawns) -> BB {
        BB fence = w_rams;
        fence |= wpawns & BitBoard::south_one(fence);
        fence |= wpawns & BitBoard::south_one(fence);
        fence |= wpawns & BitBoard::south_one(fence);
        fence |= movegen::pawn_atk_bb<false>(bpawns);
        return fence;
    };
    BB fence = make_fence(w_rams, wpawns, bpawns);
    
    // require white king south of fence & black king north of it.
    if (!(wking & BitBoard::bitscan_backward(fence)))
        return false;
    if (!(bking & BitBoard::bitscan_forward(fence)))
        return false;



    // This is the 'fence' which must be proved separates the two sides. white king cannot move on the fence.
    BB flood = Rank(Rank::FIRST).bitboard() | BitBoard::all_bits_below(fence);
    BB above = BitBoard::all_bits_above(fence);
    // is this right? maybe not. all bits above/below is just entire rows. 
    BB undefended_black_pawns = (~movegen::pawn_atk_bb<false>(bpawns)) & bpawns;
    while (true){
        BB temp = flood;
        flood |= BitBoard::east_one(flood);
        flood |= BitBoard::west_one(flood);
        flood |= BitBoard::north_one(flood) | BitBoard::south_one(flood);
        flood &= ~fence;
        if (flood == temp)
            break; // stopped moving: blocked.
        if (flood & above)
            return false; // broken through: no blockage.
        
        if (flood & undefended_black_pawns){
            // capture black pawns and recompute fence.
            BB captured = undefended_black_pawns & flood;
            bpawns &= ~captured;
            undefended_black_pawns &= ~captured;
            w_rams = white_rams(wpawns, bpawns);
            if (BitBoard::bitcount(w_rams) < 3)
                return false;

            // after capture, maybe can push pawns...
            // MAY BE OVERLY RESTRICTIVE???
            b_rams = w_rams << 8;
            forward_pushed_pawns = BitBoard::bitscan_forward(wpawns, b_rams);
            if (b_rams & movegen::pawn_atk_bb<true>(forward_pushed_pawns))
                return false; 

            fence = make_fence(w_rams, wpawns, bpawns);
        }
    }
    
    return true; 
}
}