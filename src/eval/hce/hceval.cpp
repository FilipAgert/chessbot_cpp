#include "eval/hce/hceval.h"
#include "bitboard.h"
#include "board.h"
#include "eval.h"
#include "eval/hce/utils.h"
#include "integer_representation.h"
#include "movegen.h"
#include "parameters.h"
#include "pawntable.h"
#include "state_history.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <type_traits>
namespace Eval::HCE {
HCEval::HCEval(EvalParameters params_) : params(params_) { reset(); }
void HCEval::init(Board &board) {
    pawn_stack.reset();
    uint64_t hash = 0;
    hasher.hash_both_piece<pieces::pawn>(hash, board);
    HashEntry he{hash, 0};
    pawn_stack.push(he);
}
void HCEval::reset() {
    pawn_table.clear();
    pawn_stack.reset();
}
const HCE::EvalParameters &HCEval::get_params() const { return params; }

void HCEval::pop_move(Move move, const Board &board) { pawn_stack.pop(); }
void HCEval::push_move(const HashDelta &delta, Move move, const Board &board) {
    uint64_t d = hasher.pawn_delta(delta);
    HashEntry old = pawn_stack.top();
    uint64_t newhash = old.hash ^ d;
    pawn_stack.push({newhash, 0});
#ifndef NDEBUG
    uint64_t full = 0;
    hasher.hash_both_piece<pieces::pawn>(full, board);
    assert(pawn_stack.top().hash == full);
#endif
}
template <bool use_pawn_table, typename Acc> void HCEval::acc_features_impl(HCEval *self, const Board &board, Acc &acc) {
    if constexpr (use_pawn_table)
        self->pawn_table.prefetch(self->pawn_stack.top().hash);

    if constexpr (std::is_same_v<Acc, FeatureAccumulator>) {
        acc.phase = Utils::get_phase(board);
    }
    int mat_diff = eval_material_diff(board, acc);
    eval_pst(board, acc);
    eval_mobility(board, acc);
    eval_king_distance(board, mat_diff, acc);
    OpenFiles of;
    if constexpr (use_pawn_table) {
        assert(self);
        // check in hash table.
        uint64_t hash = self->pawn_stack.top().hash;
        std::optional<PawnEntry> maybe = self->pawn_table.get(hash);
        if (!maybe) {
            PawnStructureAccumulator pawnacc{0, 0, self->params};
            of = compute_open_files(board);
            eval_pawn_structure(board, pawnacc, of);
            self->pawn_table.store(hash, pawnacc.mg, pawnacc.eg, of);
            acc.eg += pawnacc.eg;
            acc.mg += pawnacc.mg;

        } else {
            acc.eg += maybe.value().eg;
            acc.mg += maybe.value().mg;
            of.white = maybe.value().open_files.white;
            of.black = maybe.value().open_files.black;
        }
    } else {
        of = compute_open_files(board);
        eval_pawn_structure(board, acc, of);
    }

    eval_king_safety(board, acc, of);
    eval_rooks(board, acc, of);
    if constexpr (use_pawn_table) {
#ifndef NDEBUG
        ScoreAccumulator acc2{0, 0, 0, self->params};
        acc_features(board, acc2);
        assert(acc2.mg == acc.mg);
        assert(acc2.eg == acc.eg);
#endif
    }
}

template <typename Acc> void HCEval::acc_features_state(const Board &board, Acc &acc) { return acc_features_impl<true>(this, board, acc); }
template <typename Acc> void HCEval::acc_features(const Board &board, Acc &acc) { return acc_features_impl<false>(nullptr, board, acc); }
int HCEval::evaluate(const Board &board) {
    if (forced_draw_ply(board))
        return 0;
    // Eval by piece scoring.
    ScoreAccumulator acc{0, 0, 0, params};
    acc_features_state(board, acc);
    int phase = Utils::get_phase(board);
    int score = acc.shared + Utils::eval_phase_score(phase, acc.mg, acc.eg);

    if (side_cannot_win<true>(board)) {
        score = std::min(score, 0);
    }

    if (side_cannot_win<false>(board))
        score = std::max(score, 0);

    int color_fac = 1 - 2 * (board.get_turn_color() == pieces::black);
    return score * color_fac;
}
template <typename Acc> void HCEval::eval_rooks(const Board &board, Acc &acc, OpenFiles of) {
    uint8_t wopen = of.white;
    uint8_t bopen = of.black;
    uint8_t fully_open = wopen & bopen;
    uint8_t semi_open_w = wopen & ~bopen;
    uint8_t semi_open_b = bopen & ~wopen;

    BB rooksw = board.get_piece_bb<true>(pieces::rook);
    BB rooksb = board.get_piece_bb<false>(pieces::rook);
    BitLoop(rooksw) {
        int sq = BitBoard::lsb(rooksw);
        uint8_t file_bit = 1 << (sq & 7);
        if (fully_open & file_bit) {
            acc.template add<true, Feature::rook_open_file>(1);
        } else if (semi_open_w & file_bit) {
            acc.template add<true, Feature::rook_semiopen_file>(1);
        }
    }
    BitLoop(rooksb) {
        int sq = BitBoard::lsb(rooksb);
        uint8_t file_bit = 1 << (sq & 7);
        if (fully_open & file_bit) {
            acc.template add<false, Feature::rook_open_file>(1);
        } else if (semi_open_b & file_bit) {
            acc.template add<false, Feature::rook_semiopen_file>(1);
        }
    }
}
template <typename Acc> void HCEval::eval_mobility(const Board &board, Acc &acc) {
    constexpr bool omit_pawn = true;
    BB wpawn_bb = board.get_piece_bb<true>(pieces::pawn);
    BB wpawn_atk = movegen::pawn_atk_bb<true>(wpawn_bb);
    BB bpawn_bb = board.get_piece_bb<false>(pieces::pawn);
    BB bpawn_atk = movegen::pawn_atk_bb<false>(bpawn_bb);

    int king_mobility =
        board.get_piece_mobility<pieces::king, omit_pawn, true>(bpawn_atk) - board.get_piece_mobility<pieces::king, omit_pawn, false>(wpawn_atk);
    int bishop_mobility =
        board.get_piece_mobility<pieces::bishop, omit_pawn, true>(bpawn_atk) - board.get_piece_mobility<pieces::bishop, omit_pawn, false>(wpawn_atk);
    int queen_mobility =
        board.get_piece_mobility<pieces::queen, omit_pawn, true>(bpawn_atk) - board.get_piece_mobility<pieces::queen, omit_pawn, false>(wpawn_atk);
    int knight_mobility =
        board.get_piece_mobility<pieces::knight, omit_pawn, true>(bpawn_atk) - board.get_piece_mobility<pieces::knight, omit_pawn, false>(wpawn_atk);
    int rook_mobility =
        board.get_piece_mobility<pieces::rook, omit_pawn, true>(bpawn_atk) - board.get_piece_mobility<pieces::rook, omit_pawn, false>(wpawn_atk);
    int pawn_mobility = board.get_piece_mobility<pieces::pawn, false, true>(bpawn_atk) - board.get_piece_mobility<pieces::pawn, false, false>(wpawn_atk);
    acc.template add<true, Feature::Moveval, pieces::king>(king_mobility);
    acc.template add<true, Feature::Moveval, pieces::bishop>(bishop_mobility);
    acc.template add<true, Feature::Moveval, pieces::queen>(queen_mobility);
    acc.template add<true, Feature::Moveval, pieces::rook>(rook_mobility);
    acc.template add<true, Feature::Moveval, pieces::knight>(knight_mobility);
    acc.template add<true, Feature::Moveval, pieces::pawn>(pawn_mobility);
}

template <typename Acc, Piece_t p> void HCEval::eval_pst(const Board &board, Acc &acc) {
    if constexpr (p <= 6) {
        eval_single_pst<Acc, p>(board, acc);
        eval_pst<Acc, p + 1>(board, acc);
    }
}
template <typename Acc, Piece_t p> int HCEval::eval_material_diff(const Board &board, Acc &acc) {
    if constexpr (p <= 6) {
        int wpiece_cnt = board.get_num_pieces<true>(p);
        int bpiece_cnt = board.get_num_pieces<false>(p);
        int diff = (wpiece_cnt - bpiece_cnt);

        acc.template add<true, Feature::Pieceval, p>(diff);
        if constexpr (p == pieces::bishop) {
            int bishop_feature = 0;
            if (wpiece_cnt > 1) {
                bishop_feature++;
            }
            if (bpiece_cnt > 1) {
                bishop_feature--;
            }
            acc.template add<true, Feature::bishop_double_bonus>(bishop_feature);
        }
        return diff * piecevals_basic[p] + eval_material_diff<Acc, p + 1>(board, acc);
    } else {
        return 0;
    }
}
template <typename Acc, Piece_t p> void HCEval::eval_single_pst(const Board &board, Acc &acc) {
    BB wpieces = board.get_piece_bb<true>(p);
    BB bpieces = board.get_piece_bb<false>(p);
    BitLoop(wpieces) {
        int sq = BitBoard::lsb(wpieces);
        acc.template add<true, Feature::PST, p>(1, sq);
    }
    BitLoop(bpieces) {
        int sq = BitBoard::lsb(bpieces);
        acc.template add<false, Feature::PST, p>(1, sq);
    }
}
template <typename Acc> void HCEval::eval_king_distance(const Board &board, int mat_diff, Acc &acc) {
    uint8_t white_king_sq = BitBoard::lsb(board.get_piece_bb<true>(pieces::king));
    uint8_t black_king_sq = BitBoard::lsb(board.get_piece_bb<false>(pieces::king));
    uint8_t king_dist = Utils::manhattan(white_king_sq, black_king_sq);
    mat_diff = std::clamp(mat_diff, -400, 400);

    int to_scale = -mat_diff * king_dist;
    acc.template add<true, Feature::king_dist>(to_scale >> 9);
}
template <typename Acc> void HCEval::eval_king_safety(const Board &board, Acc &acc, OpenFiles of) {
    // king safety evaluation...
    // eval if we have friendly pieces near us.
    //    - Pawns in front of us.
    bool white_has_queen = board.get_piece_bb<true>(pieces::queen) > 0;
    bool black_has_queen = board.get_piece_bb<false>(pieces::queen) > 0;

    int pawn_proximity = 0;
    if (black_has_queen) {
        int wkingsq = BitBoard::lsb(board.get_piece_bb<true>(pieces::king));
        BB wking_front = masks::NS_wall_lookup[wkingsq + 64];
        pawn_proximity += BitBoard::bitcount(wking_front & board.get_piece_bb<true>(pieces::pawn));
    }
    if (white_has_queen) {
        int bkingsq = BitBoard::lsb(board.get_piece_bb<false>(pieces::king));
        BB bking_front = masks::NS_wall_lookup[bkingsq];
        pawn_proximity -= BitBoard::bitcount(bking_front & board.get_piece_bb<false>(pieces::pawn));
    }
    acc.template add<true, Feature::king_pawn_proximity_score>(pawn_proximity);

    // eval squares under attack near us
    BB white_attacks = board.get_atk_bb<true, false>();
    BB black_attacks = board.get_atk_bb<false, false>();
    uint8_t wkingsq = BitBoard::lsb(board.get_piece_bb<true>(pieces::king));
    uint8_t bkingsq = BitBoard::lsb(board.get_piece_bb<false>(pieces::king));
    int w_danger = BitBoard::bitcount(black_attacks & masks::three_x_three[wkingsq]);
    int b_danger = BitBoard::bitcount(white_attacks & masks::three_x_three[bkingsq]);
    acc.template add<true, Feature::king_attacked_square_score>(w_danger - b_danger);
    // eval open files.

    uint8_t wopen = of.white;
    uint8_t bopen = of.black;
    uint8_t fully_open = wopen & bopen;
    uint8_t semi_open_w = wopen & ~bopen;
    uint8_t semi_open_b = bopen & ~wopen;

    uint8_t file_bitw = 1 << (wkingsq & 7);
    file_bitw |= file_bitw << 1;
    file_bitw |= file_bitw >> 1;
    uint8_t file_bitb = 1 << (bkingsq & 7);
    file_bitb |= file_bitb << 1;
    file_bitb |= file_bitb >> 1;
    acc.template add<true, Feature::king_open_file>(std::popcount<uint8_t>(file_bitw & fully_open));
    acc.template add<true, Feature::king_semiopen_file>(std::popcount<uint8_t>(file_bitw & semi_open_w & (~fully_open)));
    acc.template add<false, Feature::king_open_file>(std::popcount<uint8_t>(file_bitb & fully_open));
    acc.template add<false, Feature::king_semiopen_file>(std::popcount<uint8_t>(file_bitb & semi_open_b & (~fully_open)));
}

template <typename Acc> void HCEval::eval_pawn_structure(const Board &board, Acc &acc, OpenFiles of) {
    constexpr int maxforward = 4;
    constexpr BB AFILE = ~masks::left;
    constexpr BB HFILE = ~masks::right;

    BB wpawns = board.get_piece_bb<true>(pieces::pawn);
    BB bpawns = board.get_piece_bb<false>(pieces::pawn);

    BB w_N_fill = wpawns << 8;
    BB b_S_fill = bpawns >> 8;
    for (int i = 0; i < maxforward; i++) {
        w_N_fill |= w_N_fill << 8;
        b_S_fill |= b_S_fill >> 8;
    }

    BB w_NE_fill = (HFILE & w_N_fill) << 1;
    BB b_SE_fill = (HFILE & b_S_fill) << 1;

    BB w_NW_fill = (AFILE & w_N_fill) >> 1;
    BB b_SW_fill = (AFILE & b_S_fill) >> 1;

    BB w_full_mask = w_NE_fill | w_NW_fill | w_N_fill;
    BB b_full_mask = b_SE_fill | b_SW_fill | b_S_fill;

    BB bpassed = ~w_full_mask & bpawns; // Counts black pawns not in the white passed
                                        // mask. these are all passed black pawns.
    BB wpassed = ~b_full_mask & wpawns; // Counts white pawns not in the black passed mask

    BitLoop(wpassed) { acc.template add<true, Feature::PassedDistToPromo, pieces::pawn>(1, BitBoard::lsb(wpassed)); }
    BitLoop(bpassed) { acc.template add<false, Feature::PassedDistToPromo, pieces::pawn>(1, BitBoard::lsb(bpassed)); }
    // END PASSED PAWNS
    // CALCULATE DOUBLED PAWNS
    int wdoubled = BitBoard::bitcount(w_N_fill & wpawns);
    int bdoubled = BitBoard::bitcount(b_S_fill & bpawns);

    // Calculate solo pawns (no friendly pawns on adjacent files)
    BB w_fill = w_N_fill;
    BB b_fill = b_S_fill;
    for (int i = 0; i < maxforward; i++) {
        w_fill |= w_fill >> 8;
        b_fill |= b_fill << 8;
    }
    BB w_E_fill = (HFILE & w_fill) << 1;
    BB b_E_fill = (HFILE & b_fill) << 1;

    BB w_W_fill = (AFILE & w_fill) >> 1;
    BB b_W_fill = (AFILE & b_fill) >> 1;

    BB w_sides = w_E_fill | w_W_fill;
    BB b_sides = b_E_fill | b_W_fill;

    // Number of alone pawns (no pawns on adjacent files.)
    int nsolow = BitBoard::bitcount(wpawns) - BitBoard::bitcount(w_sides & wpawns);
    int nsolob = BitBoard::bitcount(bpawns) - BitBoard::bitcount(b_sides & bpawns);
    acc.template add<true, Feature::doubled_pawn_punishment>(wdoubled - bdoubled);
    acc.template add<true, Feature::solo_pawn_punishment>(nsolow - nsolob);

    // protected pawns (by other pawns)
    BB w_pawn_atk = movegen::pawn_atk_bb<true>(wpawns);
    BB b_pawn_atk = movegen::pawn_atk_bb<false>(bpawns);

    int n_protected_w = BitBoard::bitcount(w_pawn_atk & wpawns);
    int n_protected_b = BitBoard::bitcount(b_pawn_atk & bpawns);
    // double count for passed pawns!
    n_protected_w += BitBoard::bitcount(w_pawn_atk & wpassed);
    n_protected_b += BitBoard::bitcount(b_pawn_atk & bpassed);

    acc.template add<true, Feature::pawn_support>(n_protected_w - n_protected_b);

    // backwards pawn
    // backwards pawn cannot be advanced (no support on advancing square). On half open file.
    // cannot be supported by a friendly pawn.
    // (So no pawns behind & adjacent & half open file)
    uint8_t whiteof = of.white;
    uint8_t blackof = of.black;
    BB wpawns_cp = wpawns;
    BitLoop(wpawns_cp) {
        int sq = BitBoard::lsb(wpawns_cp);
        if ((1u << (sq & 7)) & blackof) {
            // pawn is on half-open file: candidate backwards pawn
            // is candidate if there is no pawn next-to or behind this pawn.
            // advancing square should be attacked by pawns.
            // no pawns should support (or can support) this pawn.
            BB adv_support_squares = movegen::pawn_atk_bb<false>(BitBoard::one_high(sq + 8));
            BB curr_support_squares = movegen::pawn_atk_bb<false>(BitBoard::one_high(sq));
            bool unsupported = ((adv_support_squares | curr_support_squares) & wpawns) == 0;
            if (unsupported && ((BitBoard::one_high(sq + 8) & b_pawn_atk) > 0))
                acc.template add<true, Feature::backwards_pawn>(1);
        }
    }
    BB bpawns_cp = bpawns;
    BitLoop(bpawns_cp) {
        int sq = BitBoard::lsb(bpawns_cp);
        if ((1u << (sq & 7)) & whiteof) {
            // pawn is on half-open file: candidate backwards pawn
            // is candidate if there is no pawn next-to or behind this pawn.
            BB adv_support_squares = movegen::pawn_atk_bb<true>(BitBoard::one_high(sq - 8));
            BB curr_support_squares = movegen::pawn_atk_bb<true>(BitBoard::one_high(sq));
            bool unsupported = ((adv_support_squares | curr_support_squares) & bpawns) == 0;
            if (unsupported && (BitBoard::one_high(sq - 8) & w_pawn_atk))
                acc.template add<false, Feature::backwards_pawn>(1);
        }
    }
}

constexpr BB fill_files(BB pawns) {
    pawns |= pawns << 8;
    pawns |= pawns << 16;
    pawns |= pawns << 32;
    pawns |= pawns >> 8;
    pawns |= pawns >> 16;
    pawns |= pawns >> 32;
    return pawns;
}

OpenFiles HCEval::compute_open_files(const Board &board) {
    uint8_t white_no_pawns = ~static_cast<uint8_t>(fill_files(board.get_piece_bb<true>(pieces::pawn)));
    uint8_t black_no_pawns = ~static_cast<uint8_t>(fill_files(board.get_piece_bb<false>(pieces::pawn)));
    return OpenFiles{white_no_pawns, black_no_pawns};
}
template <bool is_white> bool HCEval::delta_futility_pruning_(int standing_pat, int alpha, int threshhold, const Board &board) {
    const int queen = params.shared.piecevals[pieces::queen];
    Piece_t most_valuable_piece = board.get_piece_bb<!is_white>(pieces::queen) > 0
                                      ? pieces::queen
                                      : (board.get_piece_bb<!is_white>(pieces::rook) > 0                                                       ? pieces::rook
                                         : (board.get_piece_bb<!is_white>(pieces::bishop) | board.get_piece_bb<!is_white>(pieces::knight)) > 0 ? pieces::bishop
                                                                                                                                               : pieces::pawn);
    int big_delta = params.shared.piecevals[most_valuable_piece] + threshhold;
    if (board.has_pawn_promotion<is_white>()) {
        big_delta += queen - params.shared.piecevals[pieces::pawn];
    }
    return standing_pat + big_delta < alpha;
}
bool HCEval::delta_futility_pruning(int standing_pat, int alpha, int threshhold, const Board &board) {
    bool is_white = board.get_turn_color() == pieces::white;
    if (is_white)
        return delta_futility_pruning_<true>(standing_pat, alpha, threshhold, board);

    return delta_futility_pruning_<false>(standing_pat, alpha, threshhold, board);
}

template void HCEval::acc_features(const Board &board, ScoreAccumulator &acc);
template void HCEval::acc_features(const Board &board, FeatureAccumulator &acc);
} // namespace Eval::HCE