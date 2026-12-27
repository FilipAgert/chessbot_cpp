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
struct SideMaterial {
    int total;      // including king
    int minors;     // N + B
    int knights;
    int bishops;
    bool king_on_edge;
    BB bishop_bb;
};

inline bool is_on_edge(BB king_bb) {
    return !BitBoard::bb_empty(king_bb & masks::around);
}

inline SideMaterial summarize_side(const Board& board, bool white) {
    BB knights = white ? board.get_piece_bb<true>(PieceType::KNIGHT)
                         : board.get_piece_bb<false>(PieceType::KNIGHT);
    BB bishops = white ? board.get_piece_bb<true>(PieceType::BISHOP)
                         : board.get_piece_bb<false>(PieceType::BISHOP);
    BB king    = white ? board.get_piece_bb<true>(PieceType::KING)
                         : board.get_piece_bb<false>(PieceType::KING);

    int n = BitBoard::bitcount(knights);
    int b = BitBoard::bitcount(bishops);
    int total = white ? board.get_num_pieces<true>() : board.get_num_pieces<false>();

    return SideMaterial{
        .total = total,
        .minors = n + b,
        .knights = n,
        .bishops = b,
        .king_on_edge = is_on_edge(king),
        .bishop_bb = bishops,
    };
}
inline bool same_color_bishops(BB w_bishop, BB b_bishop) {
    BB both = w_bishop | b_bishop;
    bool w_light = !BitBoard::bb_empty(w_bishop & masks::white_squares);
    bool b_light = !BitBoard::bb_empty(b_bishop & masks::white_squares);
    return (w_light == b_light) && (BitBoard::bitcount(both) == 2);
}
bool insufficient_mating_material(const Board &board) {
    if (!BitBoard::bb_empty(board.get_piece_bb(PieceType::PAWN)) ||
        !BitBoard::bb_empty(board.get_piece_bb(PieceType::ROOK)) ||
        !BitBoard::bb_empty(board.get_piece_bb(PieceType::QUEEN))) {
        return false;
    }

    SideMaterial w = summarize_side(board, true);
    SideMaterial b = summarize_side(board, false);

    if (w.total > 2 || b.total > 2)
        return false;

    // K vs K
    if (w.minors == 0 && b.minors == 0)
        return true;

    // K+minor vs K
    if (w.minors + b.minors == 1)
        return true;

    // K+B vs K+B (draw if same color)
    if (same_color_bishops(w.bishop_bb, b.bishop_bb))
        return true;

    // Is drawn if white & black king not on edge and both pieces are minor.
    if (w.minors + b.minors == 2 && !w.king_on_edge && !b.king_on_edge)
        return true;

    return false;
}
bool heuristic_drawn(const Board& board) {
    if (!BitBoard::bb_empty(board.get_piece_bb(PieceType::PAWN)) ||
        !BitBoard::bb_empty(board.get_piece_bb(PieceType::ROOK)) ||
        !BitBoard::bb_empty(board.get_piece_bb(PieceType::QUEEN))) {
        return false;
    }

    SideMaterial w = summarize_side(board, true);
    SideMaterial b = summarize_side(board, false);

    const SideMaterial& strong = (w.minors >= b.minors) ? w : b;
    const SideMaterial& weak   = (w.minors >= b.minors) ? b : w;

    if (strong.minors > 2)
        return false;

    // Minor vs minor: if neither king is on the edge, treat as drawn in heuristic mode.
    if (strong.minors == 1 && weak.minors == 1) {
        if (!strong.king_on_edge && !weak.king_on_edge)
            return true;
        if (strong.bishops == 1 && weak.bishops == 1)
            return same_color_bishops(w.bishop_bb, b.bishop_bb);
        return false;
    }

    if (weak.minors == 0 && !weak.king_on_edge) {
        // K+N+N vs K has no forced mate (heuristic draw)
        return strong.minors == 2 && strong.knights == 2;
    }

    if (weak.minors == 1) {
        if (strong.minors == 2) {
            // K+B+B vs K+B can still mate; K+N+N vs K+N / K+B+N vs K+N are heuristic draws
            if (strong.bishops == 2 && weak.bishops == 1)
                return false;
            return strong.bishops != 2;
        }
    }

    return false;
}   
// checks if winning side really can win?
bool is_winning_side_drawish(const Board&board, int eval){
    Color turn_color = board.get_turn_color();
    Color winning_color = eval >0 ? turn_color : turn_color.other();
    Color losing_color = winning_color.other();
    
    // 1 minor piece cannot win against any # of pawns
    if (board.get_piece_cnt(PieceType::PAWN, winning_color) > 0 || board.get_piece_cnt(PieceType::ROOK, winning_color) > 0 || board.get_piece_cnt(PieceType::QUEEN, winning_color) > 0)
        return false;
    // winning side only has minor piece.
    
    if (board.get_piece_cnt(PieceType::BISHOP, winning_color) + board.get_piece_cnt(PieceType::KNIGHT, winning_color) == 1){
        // winning side only has one minor piece
        
        // losing side only has pawns
        if (board.get_piece_cnt(PieceType::BISHOP, losing_color) == 0 && board.get_piece_cnt(PieceType::ROOK, losing_color) == 0 && board.get_piece_cnt(PieceType::KNIGHT, losing_color) == 0 && board.get_piece_cnt(PieceType::QUEEN, losing_color) == 0 && board.get_piece_cnt(PieceType::PAWN, losing_color) >= 1)
            return true;
    }
    return false; 
}

int Eval::evaluate(const Board&board){
    int eval = evaluate_impl(board);

    bool drawish = heuristic_drawn(board);
    if (!drawish)
        drawish = is_winning_side_drawish(board, eval);


    return drawish ? eval/16: eval;
}
} // namespace Eval