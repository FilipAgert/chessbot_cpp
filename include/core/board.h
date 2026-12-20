// Copyright 2025 Filip Agert
#ifndef BOARD_H
#define BOARD_H

#include "core/bitboard.h"
#include "core/color.h"
#include "core/coordinate.h"
#include "core/integer_representation.h"
#include "core/move.h"
#include "core/movegen.h"
#include "core/piece.h"
#include "core/types.h"
#include "utils/attribute.h"
#include "utils/constants.h"
#include <array>
#include <cassert>
#include <cstdint>
#include <span>
#include <string>
struct HashDelta {
    Piece moved_piece = Piece::NONE, placed_piece = Piece::NONE, captured_piece = Piece::NONE, rook_piece = Piece::NONE; // full piece value (color | type)
    Square from = Square::A1, to = Square::A1;
    Square capture_sq = Square::A1;                      // 0 = no capture
    Square rook_from = Square::A1, rook_to = Square::A1; // rook_piece 0 = not castling
    Castling old_castle = {}, new_castle = {};
    Square old_ep = Square::A1, new_ep = Square::A1; // squares, 0 = none
};
struct RestoreMoveInfo {
    uint8_t ply_moves = 0;
    Square ep_square = Square::A1;
    Castling castleinfo = {};
    PieceType captured = PieceType::NONE;
    HashDelta delta;
};
struct alignas(64) Board {
  private:
    std::array<BB, 7> piece_bb{};
    std::array<BB, 2> color_bb{}; // black:0
    std::array<Piece, 64> game_board;
    int full_moves;
    Castling castleinfo = {};
    Color turn_color = Color::None;
    Square en_passant_square = Square::A1;
    uint8_t ply_moves;
    // Color                 W          B
    // Bitboards: Pieces: [9-14]   [17-22].
    //            Attack: 15         23
    //            All p : 8          16

  public:
    Board();
    ~Board();
    Color get_turn_color() const { return turn_color; }
    uint8_t get_ply_moves() const { return ply_moves; }
    bool is_en_passant() const { return en_passant_square != Square::A1; }
    Square get_en_passant_square() const { return en_passant_square; }
    Castling get_castling() const { return castleinfo; }
    int get_full_moves() const { return full_moves; }
    bool is_move_quiet(const Move move) const;
    bool is_move_capture(const Move move) const;
    bool is_move_legal_expensive(const Move move);
    /**
     * @brief Checks if move is legal, but assumes that is_move_pseudolegal is already called and passed.
     *
     * @param move
     * @return true
     * @return false
     */
    template <bool is_white> bool is_move_legal_assume_pseudolegal(const Move move);
    template <bool is_white> bool is_move_pseudolegal(const Move move);

    template <bool is_white> inline constexpr void remove_piece(PieceType type, const Square square) {
        bb_remove<is_white>(type, square);
        game_board[square.square] = Piece::NONE;
    }
    template <bool is_white> inline constexpr void move_piece(PieceType type, const Square source, const Square target) {
        bb_move<is_white>(type, source, target);
        game_board[target.square] = game_board[source.square];
        game_board[source.square] = Piece::NONE;
    }

    template <bool is_white> constexpr void add_piece(PieceType type, const Square square) {
        if constexpr (is_white) {
            game_board[square.square] = Piece(type, Color::WHITE);
        } else {
            game_board[square.square] = Piece(type, Color::BLACK);
        }
        bb_add<is_white>(type, square);
    }
    /**
     * @brief Use this if Move not defined yet.
     * SHOULD NOT BE USED BY ENGINE. ONLY BY THE UCI INTERFACE.
     *
     * @tparam white_to_move white to move
     * @param[in] move move to flag
     * @return restore_move_info
     */
    template <bool white_to_move> RestoreMoveInfo do_move_no_flag(Move move) {
        assert(move.is_valid());
        PieceType moved = get_piece_at(move.from()).type();
        assert(moved != PieceType::NONE);
        switch (moved.v) {
        case PieceType::PAWN:
            // Check for ep...
            if (is_en_passant() && move.to() == en_passant_square)
                move.set_flag(Move::MOVEFLAG_pawn_ep_capture);

            if constexpr (white_to_move) {
                if (move.to().rank().rank - move.from().rank().rank == 2)
                    move.set_flag(Move::MOVEFLAG_pawn_double_push);
            } else {
                if (move.from().rank().rank - move.to().rank().rank == 2)
                    move.set_flag(Move::MOVEFLAG_pawn_double_push);
            }
            break;
        case PieceType::KING:
            if (static_cast<int>(move.from().square) - static_cast<int>(move.to().square) == 2) {
                // Positive two means queenside / long castle
                move.set_flag(Move::MOVEFLAG_long_castling);
            } else if (static_cast<int>(move.to().square) - static_cast<int>(move.from().square) == 2) {
                move.set_flag(Move::MOVEFLAG_short_castling);
            } else if (move.from() == get_castle_from_sq<white_to_move, PieceType::KING, Move::MOVEFLAG_long_castling>()) {
                move.set_flag(Move::MOVEFLAG_remove_all_castle);
            }
            break;
        case PieceType::ROOK:
            if (move.from() == get_castle_from_sq<white_to_move, PieceType::ROOK, Move::MOVEFLAG_long_castling>()) {
                move.set_flag(Move::MOVEFLAG_remove_long_castle);
            } else if (move.from() == get_castle_from_sq<white_to_move, PieceType::ROOK, Move::MOVEFLAG_short_castling>()) {
                move.set_flag(Move::MOVEFLAG_remove_short_castle);
            }
            break;
        default:
        }

        return do_move<white_to_move>(move);
    }
    template <bool white_to_move> RestoreMoveInfo do_move(Move move) {
        assert(move.is_valid());
        Move::Flag flag = move.flag();
        ASSUME(flag >= 0 && flag <= 12);

        switch (flag) {
        case Move::MOVEFLAG_silent:
            return do_move<white_to_move, Move::MOVEFLAG_silent>(move);
        case Move::MOVEFLAG_pawn_double_push:
            return do_move<white_to_move, Move::MOVEFLAG_pawn_double_push>(move);
        case Move::MOVEFLAG_pawn_ep_capture:
            return do_move<white_to_move, Move::MOVEFLAG_pawn_ep_capture>(move);
        case Move::MOVEFLAG_promote_queen:
            return do_move<white_to_move, Move::MOVEFLAG_promote_queen>(move);
        case Move::MOVEFLAG_promote_bishop:
            return do_move<white_to_move, Move::MOVEFLAG_promote_bishop>(move);
        case Move::MOVEFLAG_promote_knight:
            return do_move<white_to_move, Move::MOVEFLAG_promote_knight>(move);
        case Move::MOVEFLAG_promote_rook:
            return do_move<white_to_move, Move::MOVEFLAG_promote_rook>(move);
        case Move::MOVEFLAG_long_castling:
            return do_move<white_to_move, Move::MOVEFLAG_long_castling>(move);
        case Move::MOVEFLAG_short_castling:
            return do_move<white_to_move, Move::MOVEFLAG_short_castling>(move);
        case Move::MOVEFLAG_remove_short_castle:
            return do_move<white_to_move, Move::MOVEFLAG_remove_short_castle>(move);
        case Move::MOVEFLAG_remove_all_castle:
            return do_move<white_to_move, Move::MOVEFLAG_remove_all_castle>(move);
        case Move::MOVEFLAG_remove_long_castle:
            return do_move<white_to_move, Move::MOVEFLAG_remove_long_castle>(move);
        case Move::MOVEFLAG_null_move:
            return do_move<white_to_move, Move::MOVEFLAG_null_move>(move);
        default:
            __builtin_unreachable();
        }
        return {};
    }

    /**
     * @brief Removes castle flag if a captured piece was rook and that rook was in the corner
     * of the board
     *
     * @tparam white_to_move true if white MOVED. will remove black castle flags
     * @param[in] target target square
     */
    template <bool white_to_move> void remove_castle_flag_if_capture_rook(Square target) {
        if constexpr (white_to_move) {
            if (target == get_castle_from_sq<false, PieceType::ROOK, Move::MOVEFLAG_long_castling>()) {
                castleinfo.remove<Color::BLACK, Move::MOVEFLAG_remove_long_castle>();
            } else if (target == get_castle_from_sq<false, PieceType::ROOK, Move::MOVEFLAG_short_castling>()) {
                castleinfo.remove<Color::BLACK, Move::MOVEFLAG_remove_short_castle>();
            }
        } else {
            if (target == get_castle_from_sq<true, PieceType::ROOK, Move::MOVEFLAG_long_castling>()) {
                castleinfo.remove<Color::WHITE, Move::MOVEFLAG_remove_long_castle>();
            } else if (target == get_castle_from_sq<true, PieceType::ROOK, Move::MOVEFLAG_short_castling>()) {
                castleinfo.remove<Color::WHITE, Move::MOVEFLAG_remove_short_castle>();
            }
        }
    }

    /**
     * @brief Final do move with flag (special move)
     *
     * @tparam white_to_move [TODO:description]
     * @tparam Piece_t [TODO:description]
     * @tparam Flag_t [TODO:description]
     * @tparam Piece_t [TODO:description]
     * @param[[TODO:direction]] move [TODO:description]
     * @return [TODO:description]
     */
    template <bool white_to_move, Move::Flag flag> RestoreMoveInfo do_move(Move move) {
        PieceType captured = PieceType::NONE;
        if constexpr (flag != Move::MOVEFLAG_null_move) {
            captured = get_piece_at(move.to()).type();
        } else {
            captured = PieceType::NONE;
        }
        constexpr PieceType known_moved = []() -> PieceType {
            if constexpr (flag == Move::MOVEFLAG_pawn_double_push || flag == Move::MOVEFLAG_pawn_ep_capture || is_promotion<flag>())
                return PieceType::PAWN;
            else if constexpr (flag == Move::MOVEFLAG_remove_long_castle || flag == Move::MOVEFLAG_remove_short_castle)
                return PieceType::ROOK;
            else if constexpr (flag == Move::MOVEFLAG_remove_all_castle || flag == Move::MOVEFLAG_long_castling || flag == Move::MOVEFLAG_short_castling)
                return PieceType::KING;
            else
                return PieceType::NONE;
        }();
        const PieceType moved = (known_moved != PieceType::NONE) ? known_moved : get_piece_at(move.from()).type();

        Square old_ep = en_passant_square;
        uint8_t old_ply = ply_moves;
        Castling old_castleinfo = castleinfo;
        en_passant_square = Square::A1;
        assert(turn_color == (white_to_move ? Color::WHITE : Color::BLACK));
        change_turn(); // Changes turn color from white <-> black.
        //
        if constexpr (flag != Move::MOVEFLAG_null_move) {
            if (captured != PieceType::NONE)
                this->ply_moves = 0;
            else if (moved == PieceType::PAWN)
                this->ply_moves = 0;
            else
                this->ply_moves += 1;

            if constexpr (!white_to_move)
                full_moves += 1;
            assert(get_piece_at(move.from()).color() == (white_to_move ? Color::WHITE : Color::BLACK));
            if (captured != PieceType::NONE) {
                remove_piece<!white_to_move>(captured, move.to());
                // Only need to check if a rook was captured SINCE if a piece wasnt captured and
                // we hit a rook square, the castleflag is already removed.
                if (captured == PieceType::ROOK)
                    remove_castle_flag_if_capture_rook<white_to_move>(move.to());
            }

            move_piece<white_to_move>(moved, move.from(), move.to());

            castleinfo.remove<white_to_move ? Color::WHITE : Color::BLACK, flag>();

            if constexpr (flag == Move::MOVEFLAG_long_castling || flag == Move::MOVEFLAG_short_castling) {
                assert(abs(static_cast<int>(move.from().square) - static_cast<int>(move.to().square)) == 2);
                move_piece<white_to_move>(PieceType::ROOK, get_castle_from_sq<white_to_move, PieceType::ROOK, flag>(),
                                          get_castle_to_sq<white_to_move, PieceType::ROOK, flag>());
            }

            if constexpr (flag == Move::MOVEFLAG_pawn_double_push) {
                en_passant_square = Square((move.from().square + move.to().square) / 2);
            }

            if constexpr (flag == Move::MOVEFLAG_pawn_ep_capture) {
                if constexpr (white_to_move) { // if white to move, the enemy pawn is on square
                                               // - 8
                    remove_piece<!white_to_move>(PieceType::PAWN, Square(old_ep.square - 8));
                } else {
                    remove_piece<!white_to_move>(PieceType::PAWN, Square(old_ep.square + 8));
                }
            }
            if constexpr (is_promotion<flag>()) {
                PieceType ptype = promotion_flag<flag>();
                remove_piece<white_to_move>(PieceType::PAWN, move.to());
                add_piece<white_to_move>(ptype, move.to());
            }
        }
        return {old_ply, old_ep, old_castleinfo, captured, make_hash_delta<white_to_move, flag>(move, old_ep, old_castleinfo, moved, captured)};
    }

    template <bool white_to_move, PieceType moved, Move::Flag flag> constexpr inline Square get_castle_from_sq() const {
        static_assert(moved == PieceType::KING || moved == PieceType::ROOK);
        if constexpr (white_to_move) {
            if constexpr (moved == PieceType::KING) {
                return Square::E1;
            } else {
                if constexpr (flag == Move::MOVEFLAG_long_castling)
                    return Square::A1;
                else
                    return Square::H1;
            }
        } else {
            if constexpr (moved == PieceType::KING) {
                return Square::E8;
            } else {
                if constexpr (flag == Move::MOVEFLAG_long_castling)
                    return Square::A8;
                else
                    return Square::H8;
            }
        }
    }
    template <bool white_to_move, PieceType moved, Move::Flag flag> constexpr inline Square get_castle_to_sq() {
        static_assert(moved == PieceType::KING || moved == PieceType::ROOK);
        if constexpr (white_to_move) {
            if constexpr (moved == PieceType::KING) {
                if constexpr (flag == Move::MOVEFLAG_long_castling) {
                    return Square::C1;
                } else {
                    return Square::G1;
                }
            } else {
                if constexpr (flag == Move::MOVEFLAG_long_castling)
                    return Square::D1;
                else
                    return Square::F1;
            }
        } else {
            if constexpr (moved == PieceType::KING) {
                if constexpr (flag == Move::MOVEFLAG_long_castling) {
                    return Square::C8;
                } else {
                    return Square::G8;
                }
            } else {
                if constexpr (flag == Move::MOVEFLAG_long_castling)
                    return Square::D8;
                else
                    return Square::F8;
            }
        }
    }
    template <Move::Flag flag> static constexpr PieceType promo_type() {
        if constexpr (flag == Move::MOVEFLAG_promote_queen)
            return PieceType::QUEEN;
        else if constexpr (flag == Move::MOVEFLAG_promote_rook)
            return PieceType::ROOK;
        else if constexpr (flag == Move::MOVEFLAG_promote_bishop)
            return PieceType::BISHOP;
        else if constexpr (flag == Move::MOVEFLAG_promote_knight)
            return PieceType::KNIGHT;
        else
            return PieceType::NONE;
    }

    template <bool white_to_move, Move::Flag flag>
    HashDelta make_hash_delta(Move move, Square old_ep, Castling old_castle, PieceType moved, PieceType captured) {
        constexpr Color us = white_to_move ? Color::WHITE : Color::BLACK;
        constexpr Color them = white_to_move ? Color::BLACK : Color::WHITE;

        HashDelta d;
        if constexpr (flag == Move::MOVEFLAG_null_move) {
            d.old_castle = old_castle;
            d.new_castle = castleinfo;
            d.old_ep = old_ep;
            d.new_ep = en_passant_square;
            return d;
        }

        d.from = move.from();
        d.to = move.to();
        d.moved_piece = Piece(moved, us);
        d.placed_piece = d.moved_piece;
        if constexpr (promo_type<flag>() != PieceType::NONE)
            d.placed_piece = Piece(promo_type<flag>(), us);

        if (captured != PieceType::NONE) {
            d.captured_piece = Piece(captured, them);
            d.capture_sq = move.to();
        }
        if constexpr (flag == Move::MOVEFLAG_pawn_ep_capture) {
            d.captured_piece = Piece(PieceType::PAWN, them);
            d.capture_sq = white_to_move ? Square(old_ep.square - 8) : Square(old_ep.square + 8);
        }
        if constexpr (flag == Move::MOVEFLAG_long_castling || flag == Move::MOVEFLAG_short_castling) {
            d.rook_piece = Piece(PieceType::ROOK, us);
            d.rook_from = get_castle_from_sq<white_to_move, PieceType::ROOK, flag>();
            d.rook_to = get_castle_to_sq<white_to_move, PieceType::ROOK, flag>();
        }
        d.old_castle = old_castle;
        d.new_castle = castleinfo; // already updated at this point
        d.old_ep = old_ep;
        d.new_ep = en_passant_square; // already updated (0 unless double push)
        return d;
    }

    template <bool white_moved> void undo_move(const RestoreMoveInfo &info, const Move move) {
        ply_moves = info.ply_moves;
        castleinfo = info.castleinfo;
        if (info.ep_square != Square::A1) {
            en_passant_square = info.ep_square;
        } else {
            en_passant_square = Square::A1;
        }
        if constexpr (!white_moved)
            full_moves -= 1;
        change_turn();
        Move::Flag flag = move.flag();
        ASSUME(flag >= 0 && flag <= 12);
        PieceType captured{PieceType::NONE}, moved{PieceType::NONE};
        switch (flag) {
        case Move::MOVEFLAG_silent:
            captured = info.captured;
            moved = get_piece_at(move.to()).type();
            undo_move<white_moved, Move::MOVEFLAG_silent>(move, moved, captured);
            break;
        case Move::MOVEFLAG_pawn_ep_capture:
            undo_move<white_moved, Move::MOVEFLAG_pawn_ep_capture>(move, PieceType::PAWN, PieceType::NONE);
            break;
        case Move::MOVEFLAG_long_castling:
            undo_move<white_moved, Move::MOVEFLAG_long_castling>(move, PieceType::KING, PieceType::NONE);
            break;
        case Move::MOVEFLAG_short_castling:
            undo_move<white_moved, Move::MOVEFLAG_short_castling>(move, PieceType::KING, PieceType::NONE);
            break;
        case Move::MOVEFLAG_promote_queen:
            captured = info.captured;
            undo_move<white_moved, Move::MOVEFLAG_promote_queen>(move, PieceType::PAWN, captured);
            break;
        case Move::MOVEFLAG_promote_knight:
            captured = info.captured;
            undo_move<white_moved, Move::MOVEFLAG_promote_knight>(move, PieceType::PAWN, captured);
            break;
        case Move::MOVEFLAG_promote_bishop:
            captured = info.captured;
            undo_move<white_moved, Move::MOVEFLAG_promote_bishop>(move, PieceType::PAWN, captured);
            break;
        case Move::MOVEFLAG_promote_rook:
            captured = info.captured;
            undo_move<white_moved, Move::MOVEFLAG_promote_rook>(move, PieceType::PAWN, captured);
            break;
        case Move::MOVEFLAG_null_move:
            if constexpr (!white_moved)
                full_moves += 1;
            break; // do nothing.
        default:
            moved = get_piece_at(move.to()).type();
            captured = info.captured;
            undo_move<white_moved, Move::MOVEFLAG_silent>(move, moved, captured);
            break;
        }
    }

    inline constexpr void undo_move(const RestoreMoveInfo &info, const Move move) {
        if (turn_color == Color::WHITE)
            undo_move<false>(info, move);
        else
            undo_move<true>(info, move);
    }

    /**
     * @brief Calculates if king is in check.
     *
     * @param[in] turn_color Color of the king to be check if in check
     * @return True if checked, false if not in check
     */
    template <bool is_white, bool include_king = false> constexpr inline bool king_checked() const {
        BB king_bb = get_piece_bb<is_white>(PieceType::KING);
        Square kingsq = Square(BitBoard::lsb(king_bb));
        BB occ = occupancy();
        if ((movegen::knight_atk(kingsq) & get_piece_bb<!is_white>(PieceType::KNIGHT)))
            return true;
        if ((movegen::bishop_atk(kingsq, occ) & (get_piece_bb<!is_white>(PieceType::BISHOP) | get_piece_bb<!is_white>(PieceType::QUEEN))))
            return true;
        if ((movegen::rook_atk(kingsq, occ) & (get_piece_bb<!is_white>(PieceType::ROOK) | get_piece_bb<!is_white>(PieceType::QUEEN))))
            return true;
        if ((movegen::pawn_atk_bb<is_white>(king_bb) & get_piece_bb<!is_white>(PieceType::PAWN)))
            return true;
        if constexpr (include_king) {
            if ((movegen::king_atk(kingsq) & get_piece_bb<!is_white>(PieceType::KING)))
                return true;
        }
        return false;
    }
    /**
     * @brief Calculates locations of enemy pieces checking king.
     * For use in setting flag of movegeneration.
     * Does not check for king attacks since only legal positions are allowed.
     *
     * @param[in] turn_color Color of the king to be check if in check
     * @return BB of the pieces checking the king.
     */
    template <bool is_white> constexpr inline BB king_checkers() const {
        BB king_bb = get_piece_bb<is_white>(PieceType::KING);
        Square kingsq = Square(BitBoard::lsb(king_bb));
        BB occ = occupancy();
        BB checkers = (movegen::knight_atk(kingsq) & get_piece_bb<!is_white>(PieceType::KNIGHT));
        checkers |= movegen::bishop_atk(kingsq, occ) & (get_piece_bb<!is_white>(PieceType::BISHOP) | get_piece_bb<!is_white>(PieceType::QUEEN));
        checkers |= movegen::rook_atk(kingsq, occ) & (get_piece_bb<!is_white>(PieceType::ROOK) | get_piece_bb<!is_white>(PieceType::QUEEN));
        checkers |= movegen::pawn_atk_bb<is_white>(king_bb) & get_piece_bb<!is_white>(PieceType::PAWN);
        return checkers;
    }

    /**
     * @brief Get the all the possible legal moves and sets into provided array
     *
     * @tparam stype of move to generate.
     * @tparam is_white if is white or not.
     * @param moves array containing moves
     * @return * size_t: number of legal moves in array.
     */
    template <SearchType stype, bool is_white> size_t get_moves(std::span<Move> moves, bool in_check) {
        if (!in_check) {
            return get_moves<stype, CheckType::Nocheck, is_white>(moves, 0);
        } else {
            BB king_attackers = king_checkers<is_white>();
            if (BitBoard::bb_onebit(king_attackers)) {
                if (king_attackers &
                    (get_piece_bb<!is_white>(PieceType::BISHOP) | get_piece_bb<!is_white>(PieceType::ROOK) | get_piece_bb<!is_white>(PieceType::QUEEN))) {
                    return get_moves<stype, CheckType::SliderCheck, is_white>(moves, king_attackers);
                } else {
                    return get_moves<stype, CheckType::SingleCheck, is_white>(moves, king_attackers);
                }
            } else {
                return get_moves<stype, CheckType::DoubleCheck, is_white>(moves, king_attackers);
            }
        }
    }

    template <SearchType stype, CheckType ctype, bool is_white> size_t get_moves(std::span<Move> moves, BB king_attackers) {

        Square kingsq = Square(BitBoard::lsb(get_piece_bb<is_white>(PieceType::KING)));
        Color color = is_white ? Color::WHITE : Color::BLACK;
        BB friendly_bb = occupancy<is_white>();
        BB enemy_bb = occupancy<!is_white>();
        BB to_squares = movegen::king_moves(kingsq, friendly_bb, friendly_bb | enemy_bb, get_atk_bb<!is_white, true>(), castleinfo,
                                            color); // Already disqualifies squares that are attacked by the enemy so do not need to check for move legality.
        size_t num_moves = 0;
        if constexpr (!stype.gen_captures()) {
            to_squares &= (~enemy_bb);
        }
        if constexpr (!stype.gen_quiet()) {
            to_squares &= enemy_bb;
        }
        add_moves<is_white, PieceType::KING, stype>(moves, num_moves, to_squares, kingsq);
        // No need to test for move legality.
        if constexpr (ctype == CheckType::DoubleCheck) {
            return num_moves;
        } else { // In case of check, valid moves are: Move king, block the checker if a ray piece, or capture the piece.
            BB occ = friendly_bb | enemy_bb;
            BB queen_bb = get_piece_bb<is_white>(PieceType::QUEEN);
            BB bishop_bb = get_piece_bb<is_white>(PieceType::BISHOP);
            BB rook_bb = get_piece_bb<is_white>(PieceType::ROOK);
            BB pawn_bb = get_piece_bb<is_white>(PieceType::PAWN);
            BB knight_bb = get_piece_bb<is_white>(PieceType::KNIGHT);
            BB ep_bb = is_en_passant() ? en_passant_square.bitboard() : 0;

            // Compute pins
            BB enemy_rooks = get_piece_bb<!is_white>(PieceType::ROOK) | get_piece_bb<!is_white>(PieceType::QUEEN);
            BB enemy_bishops = get_piece_bb<!is_white>(PieceType::BISHOP) | get_piece_bb<!is_white>(PieceType::QUEEN);
            BB rook_pinmask = 0, bishop_pinmask = 0;
            if (enemy_rooks) {
                BB rook_xraymask = magic::get_rook_xray_atk_bb(kingsq, occ);
                BB pinning_rooks = enemy_rooks & rook_xraymask;
                BB pinrooktemp = pinning_rooks;
                BitLoop(pinrooktemp) {
                    uint8_t pinnerloc = BitBoard::lsb(pinrooktemp);
                    rook_pinmask |= rect_lookup[kingsq.square][pinnerloc];
                }
            }
            if (enemy_bishops) {
                BB bishop_xraymask = magic::get_bishop_xray_atk_bb(kingsq, occ);
                // If any enemy queens, bishops or rooks are present in these masks, pieces are pinned.
                BB pinning_bishops = enemy_bishops & bishop_xraymask;
                BB pinbishoptemp = pinning_bishops;
                // Generate a new mask only between king and enemy pinners, if any,
                BitLoop(pinbishoptemp) {
                    uint8_t pinnerloc = BitBoard::lsb(pinbishoptemp);
                    bishop_pinmask |= rect_lookup[kingsq.square][pinnerloc];
                }
            }
            BB pinned = rook_pinmask | bishop_pinmask;
            PinInfo pi = {kingsq, pinned};

            // In the movegenerator, if the piece to be moved is on the rook or bishop pin mask,
            // then need to obtain the rectangular mask on which it is allowed to move.
            // This can be done by popping bits in the pinning_rooks BB / pinning_bishops BB, checking if this BB is between this piece and the king.
            // If it is, the piece is only allowed to move between king and the pinee.
            BB checker_mask = ~0;
            const std::array<BB, 64> &rect_lookup_k = rect_lookup[pi.kingloc.square];
            if constexpr (ctype == CheckType::SliderCheck)
                checker_mask = rect_lookup_k[BitBoard::lsb(king_attackers)]; // Allowed to go in between, or to capture
            else if constexpr (ctype == CheckType::SingleCheck)
                checker_mask = king_attackers; // allowed to capture.
            BB allowed = get_allowed_bb<PieceType::NONE, stype>(enemy_bb, ep_bb);
            gen_add_all_moves<PieceType::QUEEN, stype, ctype, is_white>(moves, num_moves, queen_bb, friendly_bb, enemy_bb, checker_mask, allowed, pi, ep_bb);
            gen_add_all_moves<PieceType::BISHOP, stype, ctype, is_white>(moves, num_moves, bishop_bb, friendly_bb, enemy_bb, checker_mask, allowed, pi, ep_bb);
            gen_add_all_moves<PieceType::ROOK, stype, ctype, is_white>(moves, num_moves, rook_bb, friendly_bb, enemy_bb, checker_mask, allowed, pi, ep_bb);
            gen_add_all_moves<PieceType::KNIGHT, stype, ctype, is_white>(moves, num_moves, knight_bb, friendly_bb, enemy_bb, checker_mask, allowed, pi, ep_bb);

            gen_pawn_moves<stype, ctype, is_white>(moves, num_moves, pawn_bb, friendly_bb, enemy_bb, checker_mask, pi, ep_bb, king_attackers);

            return num_moves;
        }
    }
    template <PieceType ptype, SearchType s_type> BB get_allowed_bb(BB enemy_bb, BB ep_bb) {
        BB allowed = 0;
        if constexpr (s_type.gen_quiet()) {
            // contains all moves which are not captures or promotions.
            if constexpr (ptype != PieceType::PAWN)
                allowed |= ~enemy_bb;
            else
                allowed |= ~(enemy_bb | topbot | ep_bb);
        }
        if constexpr (s_type.gen_captures()) {
            if constexpr (ptype == PieceType::PAWN) {
                allowed |= (enemy_bb | ep_bb) & (~topbot);
                // do not allow promotion to last rank even if its a capture.
            } else {
                allowed |= enemy_bb;
            }
        }
        if constexpr ((ptype == PieceType::PAWN) && (s_type.gen_all_promotions() || s_type.gen_queen_promotions())) {
            allowed |= topbot;
            // pushes and captures to last rank.
        }
        return allowed;
    }

    /**
     * @brief Changes whose turn it is: white <-> black. Only the turn_color parameter
     * is changed.
     *
     */
    void change_turn() {
        turn_color = turn_color.other();
    } // Xor with color mask to change
      // color.

    void reset() {
        castleinfo = {};
        turn_color = Color::None;
        en_passant_square = Square::A1;
        ply_moves = err_val8;
        full_moves = err_val8;
        clear_board();
    }

    /**
     * @brief Takes a FEN string and sets it into the board state.
     *
     * @param FEN String containing FEN
     * @return true : Successfully parsed FEN.
     * @return false : Did not succesfully parse FEN. BoardState undefined
     */
    bool read_fen(const std::string &FEN);

    /**
     * @brief Outputs fen from state.
     *
     * @return std::string
     */
    std::string fen_from_state() const;
    void Display_board();
    bool operator==(const Board &other) const;
    explicit Board(const std::string &fen);

    inline Piece get_piece_at(Rank rank, File file) const { return get_piece_at(Square(file, rank)); }

    inline Piece get_piece_at(Square square) const {
        ASSUME(square.square < 64);
        return game_board[square.square];
    }

    bool is_square_empty(Square square) const;

    void clear_board();

    /**
     * @brief Gets number of pieces for a player
     *
     * @tparam is_white white or black
     * @return number of pieces for selected player
     */
    template <bool is_white> inline constexpr uint8_t get_num_pieces() const { return BitBoard::bitcount(occupancy<is_white>()); }
    inline constexpr uint8_t get_num_pieces() const { return get_num_pieces<true>() + get_num_pieces<false>(); }
    /**
     * @brief Get the num pieces for player/piece type.
     *
     * @tparam is_white
     * @tparam p
     * @return constexpr uint8_t
     */
    template <bool is_white> inline constexpr uint8_t get_num_pieces(PieceType p) const { return BitBoard::bitcount(get_piece_bb<is_white>(p)); }

    /**
     * @brief Gets the attack bitboard for a given color. These are squares that are
     * threatened by this player.
     *
     * @tparam exclude_kingocc - For if the opponent king should be xrayed through: useful if searching for king moves.
     * @param[in] color Color of player you want to get atk bitboard for
     * @return [ALl squares under attack by given player.]
     */
    template <bool for_white, bool exclude_kingocc> constexpr inline uint64_t get_atk_bb() const {
        BB friendly_pieces = occupancy<for_white>();
        BB enemy_pieces = occupancy<!for_white>();
        BB occ = (friendly_pieces | enemy_pieces);
        if constexpr (exclude_kingocc)
            occ &= ~(get_piece_bb<!for_white>(PieceType::KING));
        BB queen_bb = get_piece_bb<for_white>(PieceType::QUEEN);
        BB bishop_bb = get_piece_bb<for_white>(PieceType::BISHOP);
        BB rook_bb = get_piece_bb<for_white>(PieceType::ROOK);
        BB pawn_bb = get_piece_bb<for_white>(PieceType::PAWN);
        BB king_bb = get_piece_bb<for_white>(PieceType::KING);
        BB knight_bb = get_piece_bb<for_white>(PieceType::KNIGHT);

        bishop_bb = movegen::bishop_atk_bb(bishop_bb | queen_bb, occ);
        rook_bb = movegen::rook_atk_bb(rook_bb | queen_bb, occ);
        knight_bb = movegen::knight_atk_bb(knight_bb);
        pawn_bb = movegen::pawn_atk_bb<for_white>(pawn_bb);
        king_bb = movegen::king_atk_bb(king_bb);
        return bishop_bb | rook_bb | knight_bb | pawn_bb | king_bb;
    }

    /**
     * @brief Gets piece bitboard compile time.
     *
     * @tparam pval [Value of piece]
     * @tparam is_white get white or black piece
     * @return Bitboard of piece
     */
    template <bool is_white> constexpr inline BB get_piece_bb(PieceType p) const {
        ASSUME(p.v <= PieceType::PAWN);
        return color_bb[is_white] & piece_bb[p.v];
    }
    /**
     * @brief Gets piece bitboard compile time.
     * @tparam pval [Value of piece]
     * @return Bitboard of piece
     */
    constexpr inline BB get_piece_bb(PieceType p, Color col) const {
        if (col == Color::WHITE)
            return get_piece_bb<true>(p);
        else
            return get_piece_bb<false>(p);
    }
    constexpr inline BB get_piece_bb(PieceType p) const { return piece_bb[p.v]; }
    /**
     * @brief Gets number of pieces of a type and color on the board.
     *
     * @tparam Piece_t piece type
     * @tparam is_white flag if white or not
     * @return Number of pieces
     */
    template <PieceType piece, bool is_white> constexpr inline uint8_t get_piece_cnt() const { return BitBoard::bitcount(get_piece_bb<is_white>(piece)); }

    constexpr inline BB occupancy() const { return occupancy<true>() | occupancy<false>(); }
    template <bool is_white> constexpr inline BB occupancy() const {
        if constexpr (is_white)
            return color_bb[1];
        else
            return color_bb[0];
    }

    template <bool is_white> bool has_pawn_promotion() const {
        return false;
        BB possible_pawn_promos = movegen::pawn_moves<is_white>(get_piece_bb<is_white>(PieceType::PAWN) & get_pawn_pre_promote_rank<is_white>().bitboard(),
                                                                occupancy<is_white>(), occupancy<!is_white>(), 0x0);
        return possible_pawn_promos > 0;
    }

  protected:
    // gets rank that pawn promotes on.
    template <bool is_white> Rank get_pawn_promote_rank() const {
        if constexpr (is_white)
            return Rank::EIGHT;
        else
            return Rank::FIRST;
    }
    /**
     * @brief Get the the rank of pawn promotion one square before
     *
     * @tparam is_white
     * @return int
     */
    template <bool is_white> Rank get_pawn_pre_promote_rank() const {
        if constexpr (is_white)
            return Rank::SEVENTH;
        else
            return Rank::SECOND;
    }
    /**
     * @brief From a bitboard of attacked squares, generate all moves and add to array
     *
     * @param[inout] moves array of moves to be added to
     * @param[inout] num_moves number of moves before routine on in, number of moves
     * after routine on out
     * @param[in] to_bb bitboard containing attacking squares. will be destroyed by
     * calling this routine
     * @param[in] from from square.
     */
    template <bool is_white, PieceType type, SearchType stype> void add_moves(std::span<Move> moves, size_t &num_moves, uint64_t &to_bb, const Square from) {
        constexpr Square friendly_longsq = is_white ? Square::A1 : Square::A8;
        constexpr Square friendly_shortsq = is_white ? Square::H1 : Square::H8;
        BitLoop(to_bb) {
            Square lsb = static_cast<Square::S>(BitBoard::lsb(to_bb));
            Move::Flag flag = Move::MOVEFLAG_silent;
            if constexpr (type == PieceType::PAWN) {
                if (lsb.rank() == get_pawn_promote_rank<is_white>()) {
                    if constexpr (stype.gen_all_promotions()) {
                        for (PieceType ptype : PieceType::PROMOS)
                            moves[num_moves++] = Move(from, lsb, ptype);
                    } else if constexpr (stype.gen_queen_promotions()) {
                        moves[num_moves++] = Move(from, lsb, PieceType(PieceType::QUEEN));
                    }

                    // flag set automatically in move constructor.
                    continue;
                } else {
                    if (lsb == en_passant_square) {
                        flag = Move::MOVEFLAG_pawn_ep_capture;
                        // Need to check for if move is legal or not.
                        Move testmove = Move(from, lsb, flag);
                        auto info = do_move<is_white, Move::MOVEFLAG_pawn_ep_capture>(testmove);
                        bool iskingcheck = king_checked<is_white>();
                        undo_move<is_white>(info, testmove);
                        if (iskingcheck)
                            continue;

                    } else if (std::abs(from.rank().rank - lsb.rank().rank) == 2) {
                        flag = Move::MOVEFLAG_pawn_double_push;
                    }
                }
            } else if constexpr (type == PieceType::KING) {
                int diff = lsb.square - from.square;
                if (diff == 2) {
                    flag = Move::MOVEFLAG_short_castling;
                } else if (diff == -2) {
                    flag = Move::MOVEFLAG_long_castling;
                } else if (from == get_castle_from_sq<is_white, PieceType::KING, Move::MOVEFLAG_long_castling>()) {
                    flag = Move::MOVEFLAG_remove_all_castle;
                }
            } else if constexpr (type == PieceType::ROOK) {
                if (from == friendly_longsq)
                    flag = Move::MOVEFLAG_remove_long_castle;
                else if (from == friendly_shortsq)
                    flag = Move::MOVEFLAG_remove_short_castle;
            }
            moves[num_moves++] = Move(from, lsb, flag);
        }
    }

    /**
     * @brief For a bitboard with locations of pieces, generate all possible
     * moves and add to move vector
     *
     * @tparam[in] ptype type of piece.
     * @tparam[in] stype type of search.
     * @param[inout] moves array containing moves generated so far. will be
     * filled with new moves
     * @param[inout] num_moves number of moves generated before this
     * subroutine on in, increased by number of moves this routine generated
     * on oute
     * @param[in] piece_bb bitboard with piece locations. destroyed by this
     * method
     * @param[in] friendly_bb bb with all friendly pieces
     * @param[in] enemy_bb bb with all enemy pieces
     * @param[in] ep_bb bitboard with en passant square
     * @param[in] castleinfo int containing info about a castle
     * @param[in] turn_color color of player
     */
    template <PieceType ptype, SearchType stype, CheckType ctype, bool is_white>
    void gen_add_all_moves(std::span<Move> moves, size_t &num_moves, uint64_t piece_bb, const uint64_t friendly_bb, const uint64_t enemy_bb,
                           const BB checker_mask, const BB allowed, const PinInfo pi, const uint64_t ep_bb) {
        static_assert(ptype != PieceType::PAWN, "Use the dedicated pawn function");
        const BB pinned = pi.pinned;
        if constexpr (ptype == PieceType::KNIGHT)
            piece_bb &= ~pinned;

        BitLoop(piece_bb) {
            Square sq = Square(BitBoard::lsb(piece_bb));
            BB to_sqs = to_squares<ptype, is_white>(sq, friendly_bb, enemy_bb, ep_bb);
            to_sqs &= allowed;
            if constexpr (ctype == CheckType::SingleCheck || ctype == CheckType::SliderCheck)
                to_sqs &= checker_mask;
            if (pinned & sq.bitboard()) // if pc pinned
                to_sqs &= line_lookup[pi.kingloc.square][sq.square];
            add_moves<is_white, ptype, stype>(moves, num_moves, to_sqs, sq);
        }
    }

    template <bool w> static constexpr int D_PUSH = w ? 8 : -8;
    template <bool w> static constexpr int D_WEST = w ? 7 : -9;
    template <bool w> static constexpr int D_EAST = w ? 9 : -7;
    template <bool w>
    static constexpr BB RANK3 = w ? Rank(Rank::THIRD).bitboard()
                                  : Rank(Rank::SIXTH).bitboard(); // masks::bottom << 16 : masks::top >> 16; // rank the pawns land on after a single push

    template <bool w, SearchType stype, bool promo, Move::Flag flag = Move::MOVEFLAG_silent>
    void emit_pawn(std::span<Move> moves, size_t &num_moves, BB to_bb, int delta) {
        BitLoop(to_bb) {
            Square to = Square(BitBoard::lsb(to_bb));
            Square from = Square(to.square - delta);
            if constexpr (!promo) {
                moves[num_moves++] = Move(from, to, flag);
            } else if constexpr (stype.gen_all_promotions()) { // pass stype as a template param
                moves[num_moves++] = Move(from, to, Move::MOVEFLAG_promote_queen);
                moves[num_moves++] = Move(from, to, Move::MOVEFLAG_promote_rook);
                moves[num_moves++] = Move(from, to, Move::MOVEFLAG_promote_bishop);
                moves[num_moves++] = Move(from, to, Move::MOVEFLAG_promote_knight);
            } else {
                moves[num_moves++] = Move(from, to, Move::MOVEFLAG_promote_queen);
            }
        }
    }

    template <SearchType stype, CheckType ctype, bool is_white>
    void gen_pawn_moves(std::span<Move> moves, size_t &num_moves, BB pawns, BB friendly, BB enemy, BB checker_mask, const PinInfo pi, BB ep_bb,
                        BB king_attackers) {
        BB pinned = pi.pinned;
        BB free_pawns = pawns & ~pinned;
        BB empty = ~(friendly | enemy);

        BB push1 = movegen::pawn_push_up<is_white>(free_pawns) & empty;
        BB push2 = movegen::pawn_push_up<is_white>(push1 & RANK3<is_white>) & empty;
        BB west = movegen::pawn_cap_west<is_white>(free_pawns) & enemy;
        BB east = movegen::pawn_cap_east<is_white>(free_pawns) & enemy;
        // (Ep handled seperately)
        if constexpr (ctype == CheckType::SingleCheck || ctype == CheckType::SliderCheck) {
            push1 &= checker_mask;
            push2 &= checker_mask;
            west &= checker_mask;
            east &= checker_mask;
        }

        constexpr bool promos = stype.gen_all_promotions() || stype.gen_queen_promotions();
        if constexpr (stype.gen_quiet()) {
            emit_pawn<is_white, stype, false>(moves, num_moves, push1 & ~topbot, D_PUSH<is_white>);
            emit_pawn<is_white, stype, false, Move::MOVEFLAG_pawn_double_push>(moves, num_moves, push2, 2 * D_PUSH<is_white>);
        }
        if constexpr (stype.gen_captures()) {
            emit_pawn<is_white, stype, false>(moves, num_moves, west & ~topbot, D_WEST<is_white>);
            emit_pawn<is_white, stype, false>(moves, num_moves, east & ~topbot, D_EAST<is_white>);
        }
        if constexpr (promos) {
            emit_pawn<is_white, stype, true>(moves, num_moves, push1 & topbot, D_PUSH<is_white>);
            emit_pawn<is_white, stype, true>(moves, num_moves, west & topbot, D_WEST<is_white>);
            emit_pawn<is_white, stype, true>(moves, num_moves, east & topbot, D_EAST<is_white>);
        }
        // pinned pawns!
        BB pp = pawns & pinned;
        BitLoop(pp) {
            Square sq = Square(BitBoard::lsb(pp));
            BB to = movegen::pawn_moves<is_white>(sq.bitboard(), friendly, enemy, 0);
            to &= line_lookup[pi.kingloc.square][sq.square] & get_allowed_bb<PieceType::PAWN, stype>(enemy, 0);
            // we handle ep explicitly later.
            if constexpr (ctype == CheckType::SingleCheck || ctype == CheckType::SliderCheck)
                to &= checker_mask;
            add_moves<is_white, PieceType::PAWN, stype>(moves, num_moves, to, sq);
        }

        // en passant.
        if constexpr (stype.gen_captures()) {
            if (ep_bb)
                gen_ep<is_white, ctype>(moves, num_moves, pawns, ep_bb, king_attackers);
        }
    }
    /**
     * @brief does the en passant capture test. can speedup with pins instead of do/undo move.
     *
     * @tparam is_white
     * @tparam ctype
     * @param moves
     * @param num_moves
     * @param pawns
     * @param friendly
     * @param enemy
     * @param ep_bb
     * @param ksq
     * @param king_attacker
     */
    template <bool is_white, CheckType ctype> void gen_ep(std::span<Move> moves, size_t &num_moves, BB pawns, BB ep_bb, BB king_attacker) {
        const BB captured = is_white ? ep_bb >> 8 : ep_bb << 8; // pawn being captured in ep

        if constexpr (ctype == CheckType::SingleCheck)
            if (!(king_attacker & captured))
                return; // if king is attacked and its not this piece, the ep is useless

        BB attackers = pawns & movegen::pawn_atk_bb<!is_white>(ep_bb);
        Square to = Square(BitBoard::lsb(ep_bb));

        BitLoop(attackers) {
            Square from = Square(BitBoard::lsb(attackers));
            Move testmove = Move(from, to, Move::MOVEFLAG_pawn_ep_capture);
            auto info = do_move<is_white, Move::MOVEFLAG_pawn_ep_capture>(testmove);
            bool iskingcheck = king_checked<is_white>();
            undo_move<is_white>(info, testmove);
            if (iskingcheck)
                continue;

            moves[num_moves++] = testmove;
        }
    }

    /**
     * @brief For a given piece type, generate all possible to squares.
     *
     * @tparam[in] ptype Piece type
     * @tparam[in] s_type type of search to be conducted.
     * @param[in] sq Square of piece
     * @param[in] friendly_bb Bit board of all friendly pieces
     * @param[in] enemy_bb Bit board of all enemy pieces
     * @param[in] ep_bb En passant bit board
     * @param[in castleinfo Integer containing castle information
     * @param[in] turn_color Color of player to eval
     * @return bitboard containing ones in the squares where this piece (or
     * pieces) can move to.
     */
    template <PieceType ptype, bool is_white> BB to_squares(Square sq, BB friendly_bb, BB enemy_bb, BB ep_bb) const {
        BB piece_bb = sq.bitboard();
        BB to_squares;
        if constexpr (ptype == PieceType::PAWN) {
            to_squares = movegen::pawn_moves<is_white>(piece_bb, friendly_bb, enemy_bb, ep_bb);
        } else if constexpr (ptype == PieceType::BISHOP) {
            to_squares = movegen::bishop_moves_sq(sq, friendly_bb, enemy_bb);
        } else if constexpr (ptype == PieceType::KNIGHT) {
            to_squares = movegen::knight_moves(sq, friendly_bb);
        } else if constexpr (ptype == PieceType::ROOK) {
            to_squares = movegen::rook_moves_sq(sq, friendly_bb, enemy_bb);
        } else if constexpr (ptype == PieceType::QUEEN) {
            to_squares = movegen::queen_moves_sq(sq, friendly_bb, enemy_bb);
        } else if constexpr (ptype == PieceType::KING) {
            static_assert(ptype != ptype, "Not handled here.");
        }
        return to_squares;
    }
    /**
     * @brief Handles moving piece on bitboard.
     * board.
     *
     * @param[in] from index of from square
     * @param[in] to index of to square c2c4 e7e6 c4d5 e6d5 c1g5 b8d7 e2e3 h7h6 g5h4
info depth 13 seldepth 16 score cp -19 time 22 nodes 43506 nps 1977545 hashfull 578 pv d7d5 d2d4 g8f6 c2c4 e7e6 c4d5 e6d5 c1g5 b8d7 e2e3 h7h6 g5h4 f8b4
info depth 14 seldepth 16 score cp -22 time 28 nodes 55925 nps 1997321 hashfull 578 pv d7d5 d2d4 g8f6 c2c4 e7e6 c4d5 e6d5 c1g5 b8d7 e2e3 h7h6 g5h4 f8b4 b1c3
info depth 15 seldepth 16 score cp -22 time 48 nodes 85599 nps 1783312 hashfull 578 pv d7d5 d2d4 g8f6 c2c4 e7e6 c4d5 e6d5 c1g5 b8d7 e2e3 h7h6 g5h4 f8b4 b1c3
g7g5 info depth 16 seldepth 18 score cp -22 time 92 nodes 152290 nps 1655326 hashfull 578 pv d7d5 d2d4 g8f6 c2c4 e7e6 c4d5 e6d5 c1g5 b8d7 e2e3 h7h6 g5h4 f8b4
b1c3 g7g5 h4g3 info depth 17 seldepth 20 score cp -22 time 209 nodes 347227 nps 1661373 hashfull 578 pv d7d5 d2d4 g8f6 c2c4 e7e6 c4d5 e6d5 c1g5 b8d7 e2e3 h7h6
g5h4 f8b4 b1c3 g7g5 h4g3 f6e4 info depth 18 seldepth 21 score cp -22 time 285 nodes 475738 nps 1669256 hashfull 579 pv d7d5 d2d4 g8f6 c2c4 e7e6 c4d5 e6d5 c1g5
b8d7 e2e3 h7h6 g5h4 f8b4 b1c3 g7g5 h4g3 f6e4 d1c2
     */
    template <bool is_white> constexpr inline void bb_move(PieceType p, const Square from, const Square to) {
        assert(p.v <= PieceType::PAWN);
        ASSUME(from.square < 64);
        ASSUME(to.square < 64);
        ASSUME(p.v <= PieceType::PAWN);
        BB change = from.bitboard() | to.bitboard();

        piece_bb[p.v] ^= change;
        color_bb[is_white] ^= change;
    }
    /**
     * @brief Handles removing piece on bitboard.
     * before removing piece on board.
     *
     * @param[in] sq index of square to remove piece from
     * @param[in] piece to add
     */
    template <bool is_white> constexpr inline void bb_remove(PieceType p, const Square sq) {
        ASSUME(sq.square < 64);
        ASSUME(p.v <= PieceType::PAWN);
        BB bb = sq.bitboard();
        piece_bb[p.v] &= ~bb;
        color_bb[is_white] &= ~bb;
    }
    /**
     * @brief Handles moving piece on bitboard.
     * board.
     *
     * @param[in] from index of from square
     * @param[in] piece to add
     */
    template <bool is_white> constexpr inline void bb_add(PieceType p, const Square sq) {
        ASSUME(sq.square < 64);
        ASSUME(p.v <= PieceType::PAWN);
        BB bb = sq.bitboard();
        piece_bb[p.v] |= bb;
        color_bb[is_white] |= bb;
    }
    /**
     * @brief Loud undo moves. These are: Promotion, castling or ep capture.
     *
     * @tparam white_moved true if white moved
     * @tparam piece type of piece moved
     * @tparam flag flag to determine type of move
     * @tparam capture type of piece captured (during promotion)
     * @param[in] move move to restore
     */
    template <bool white_moved, Move::Flag flag> constexpr void undo_move(const Move move, PieceType moved, PieceType captured) {
        if constexpr (is_promotion<flag>()) {
            add_piece<white_moved>(PieceType::PAWN, move.from());
            remove_piece<white_moved>(promotion_flag<flag>(), move.to());
        } else {
            move_piece<white_moved>(moved, move.to(), move.from());
        }
        if constexpr (flag == Move::MOVEFLAG_pawn_ep_capture) {
            if constexpr (white_moved) // if white to move, the enemy pawn was on square - 8
                add_piece<!white_moved>(PieceType::PAWN, Square(move.to().square - 8));
            else
                add_piece<!white_moved>(PieceType::PAWN, Square(move.to().square + 8));

        } else if (captured != PieceType::NONE) {
            // If capture: restore captured piece
            add_piece<!white_moved>(captured, move.to());
        }

        if constexpr (flag == Move::MOVEFLAG_long_castling) {
            move_piece<white_moved>(PieceType::ROOK, get_castle_to_sq<white_moved, PieceType::ROOK, Move::MOVEFLAG_long_castling>(),
                                    get_castle_from_sq<white_moved, PieceType::ROOK, Move::MOVEFLAG_long_castling>());
        }
        if constexpr (flag == Move::MOVEFLAG_short_castling) {
            move_piece<white_moved>(PieceType::ROOK, get_castle_to_sq<white_moved, PieceType::ROOK, Move::MOVEFLAG_short_castling>(),
                                    get_castle_from_sq<white_moved, PieceType::ROOK, Move::MOVEFLAG_short_castling>());
        }
    }
};
#endif
