#include "eval/eval.h"
#include "bitboard.h"
#include "piece.h"
namespace Eval {
bool forced_draw_ply(const Board &board) {
    if (board.get_ply_moves() >= 100)
        return true;
    else
        return false;
}
std::optional<int> moves_to_mate(int score) {
    // Negative score should remain negative.
    int dist = abs(abs(score) - MATE_SCORE);
    int move_to_mate = (dist + 1) / 2; // from ply to moves.
    if (move_to_mate < 100) {
        return std::make_optional(move_to_mate * (score / abs(score)));
    } else {
        return {};
    }
}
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

bool heuristic_drawn(const Board& board){
    if(!BitBoard::bb_empty(board.get_piece_bb(PieceType::PAWN)) || !BitBoard::bb_empty(board.get_piece_bb(PieceType::ROOK)) || !BitBoard::bb_empty(board.get_piece_bb(PieceType::QUEEN)))
        return false;
    // now no pawns guaranteed
    // no rooks nor queens guaranteed
    int black_num_pieces = board.get_num_pieces<false>();
    int white_num_pieces = board.get_num_pieces<true>();

    bool white_weaker = white_num_pieces < black_num_pieces;

    int stronger_n, stronger_b, weaker_n, weaker_b;
    if(white_weaker){
        stronger_n = BitBoard::bitcount(board.get_num_pieces<false>(PieceType::KNIGHT));
        stronger_b = BitBoard::bitcount(board.get_num_pieces<false>(PieceType::BISHOP));
        weaker_n  = BitBoard::bitcount(board.get_num_pieces<true>(PieceType::KNIGHT));
        weaker_b = BitBoard::bitcount(board.get_num_pieces<true>(PieceType::BISHOP));
    } else{
        stronger_n = BitBoard::bitcount(board.get_num_pieces<true>(PieceType::KNIGHT));
        stronger_b = BitBoard::bitcount(board.get_num_pieces<true>(PieceType::BISHOP));
        weaker_n  = BitBoard::bitcount(board.get_num_pieces<false>(PieceType::KNIGHT));
        weaker_b = BitBoard::bitcount(board.get_num_pieces<false>(PieceType::BISHOP));
    }
    
    int stronger_minor = stronger_n + stronger_b;
    if (stronger_minor > 2)
        return false; 
    int weaker_minor = weaker_n + weaker_b;
    
    if (weaker_minor == 0){
        if (stronger_minor == stronger_n && stronger_n <= 2)
            return true;
        // KNN vs K
    }
    else if (weaker_minor == 1){
        if (stronger_minor == 1)
            return true;
        // KM vs KM
        
        if (stronger_minor == 2){
            if (stronger_b == 2 && weaker_b == 1)
                return true;
            //KBB vs KB
            else if (stronger_b != 2)
                return true;
            // KM vs KMM if KMM != 2 bishops
        }

    }
    // KNN vs K = drawn
    // K + minor piece vs king + minor piece =drawn
    // Minor piece vs 2N = drawn
    // 2B vs B = drawn
    // 2 minor piece vs 1 = draw (unless 2 bishop)
    return false;
}

int Eval::evaluate(const Board&board){
    int eval = evaluate_impl(board);

    bool drawish = heuristic_drawn(board);

    return drawish ? eval/16: eval;
}
} // namespace Eval