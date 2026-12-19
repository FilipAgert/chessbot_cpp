// Copyright 2025 Filip Agert
#ifndef BOARD_H
#define BOARD_H

#include "core/bitboard.h"
#include "core/integer_representation.h"
#include "core/move.h"
#include "core/movegen.h"
#include "core/notation_interface.h"
#include "core/piece.h"
#include "utils/attribute.h"
#include "utils/constants.h"
#include <array>
#include <cassert>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
struct HashDelta {
    uint8_t moved_piece = 0, placed_piece = 0; // full piece value (color | type)
    uint8_t from = 0, to = 0;
    uint8_t captured_piece = 0, capture_sq = 0;         // 0 = no capture
    uint8_t rook_piece = 0, rook_from = 0, rook_to = 0; // rook_piece 0 = not castling
    uint8_t old_castle = 0, new_castle = 0;
    uint8_t old_ep = 0, new_ep = 0; // squares, 0 = none
};
struct RestoreMoveInfo {
    uint8_t ply_moves = 0;
    uint8_t ep_square = 0;
    uint8_t castleinfo = 0;
    Piece_t captured = 0;
    HashDelta delta;
};
struct alignas(64) Board {
  private:
    std::array<BB, 7> piece_bb{};
    std::array<BB, 2> color_bb{}; // black:0
    std::array<Piece, 64> game_board;
    int full_moves;
    uint8_t castleinfo = err_val8;
    uint8_t turn_color = err_val8; // 0b01000 for white 0b10000 for black
    uint8_t en_passant_square = 0;
    uint8_t check = 0; // 0 For no check, white for white checked, black for black checked.
    uint8_t ply_moves;
    // Color                 W          B
    // Bitboards: Pieces: [9-14]   [17-22].
    //            Attack: 15         23
    //            All p : 8          16

  public:
    Board();
    ~Board();
    uint8_t get_turn_color() const { return turn_color; }
    uint8_t get_ply_moves() const { return ply_moves; }
    bool get_en_passant() const { return en_passant_square > 0; }
    uint8_t get_en_passant_square() const { return en_passant_square; }
    uint8_t get_castling() const { return castleinfo; }
    int get_full_moves() const { return full_moves; }
    bool is_move_quiet(const Move move) const;
    bool is_move_capture(const Move move) const;
    uint8_t get_check() const { return check; }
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

    template <bool is_white> inline constexpr void remove_piece(Piece_t type, const uint8_t square) {
        bb_remove<is_white>(type, square);
        game_board[square] = none_piece;
    }
    template <bool is_white> inline constexpr void move_piece(Piece_t type, const uint8_t source, const uint8_t target) {
        bb_move<is_white>(type, source, target);
        game_board[target] = game_board[source];
        game_board[source] = none_piece;
    }

    template <bool is_white> constexpr void add_piece(Piece_t type, const uint8_t square) {
        if constexpr (is_white) {
            game_board[square] = Piece(pieces::white | type);
        } else {
            game_board[square] = Piece(pieces::black | type);
        }
        bb_add<is_white>(type, square);
    }
    /**
     * @brief Use this if moveflag not defined yet.
     * SHOULD NOT BE USED BY ENGINE. ONLY BY THE UCI INTERFACE.
     *
     * @tparam white_to_move white to move
     * @param[in] move move to flag
     * @return restore_move_info
     */
    template <bool white_to_move> RestoreMoveInfo do_move_no_flag(Move move) {
        assert(move.is_valid());
        Piece_t moved = get_piece_at(move.source).get_type();
        assert(moved != pieces::none);
        switch (moved) {
        case pieces::pawn:
            // Check for ep...
            if (move.target == en_passant_square && en_passant_square != 0)
                move.flag = moveflag::MOVEFLAG_pawn_ep_capture;

            if constexpr (white_to_move) {
                if (move.target - move.source == 16)
                    move.flag = moveflag::MOVEFLAG_pawn_double_push;
            } else {
                if (move.source - move.target == 16)
                    move.flag = moveflag::MOVEFLAG_pawn_double_push;
            }
            break;
        case pieces::king:
            if (static_cast<int>(move.source) - static_cast<int>(move.target) == 2) {
                // Positive two means queenside / long castle
                move.flag = moveflag::MOVEFLAG_long_castling;
            } else if (static_cast<int>(move.target) - static_cast<int>(move.source) == 2) {
                move.flag = moveflag::MOVEFLAG_short_castling;
            } else if (move.source == get_castle_from_sq<white_to_move, pieces::king, moveflag::MOVEFLAG_long_castling>()) {
                move.flag = moveflag::MOVEFLAG_remove_all_castle;
            }
            break;
        case pieces::rook:
            if (move.source == get_castle_from_sq<white_to_move, pieces::rook, moveflag::MOVEFLAG_long_castling>()) {
                move.flag = moveflag::MOVEFLAG_remove_long_castle;
            } else if (move.source == get_castle_from_sq<white_to_move, pieces::rook, moveflag::MOVEFLAG_short_castling>()) {
                move.flag = moveflag::MOVEFLAG_remove_short_castle;
            }
            break;
        }

        return do_move<white_to_move>(move);
    }
    template <bool white_to_move> constexpr inline RestoreMoveInfo do_move(Move move) {
        assert(move.is_valid());
        ASSUME(move.flag >= 0 && move.flag <= 12);

        switch (move.flag) {
        case moveflag::MOVEFLAG_silent:
            return do_move<white_to_move, moveflag::MOVEFLAG_silent>(move);
        case moveflag::MOVEFLAG_pawn_double_push:
            return do_move<white_to_move, moveflag::MOVEFLAG_pawn_double_push>(move);
        case moveflag::MOVEFLAG_pawn_ep_capture:
            return do_move<white_to_move, moveflag::MOVEFLAG_pawn_ep_capture>(move);
        case moveflag::MOVEFLAG_promote_queen:
            return do_move<white_to_move, moveflag::MOVEFLAG_promote_queen>(move);
        case moveflag::MOVEFLAG_promote_bishop:
            return do_move<white_to_move, moveflag::MOVEFLAG_promote_bishop>(move);
        case moveflag::MOVEFLAG_promote_knight:
            return do_move<white_to_move, moveflag::MOVEFLAG_promote_knight>(move);
        case moveflag::MOVEFLAG_promote_rook:
            return do_move<white_to_move, moveflag::MOVEFLAG_promote_rook>(move);
        case moveflag::MOVEFLAG_long_castling:
            return do_move<white_to_move, moveflag::MOVEFLAG_long_castling>(move);
        case moveflag::MOVEFLAG_short_castling:
            return do_move<white_to_move, moveflag::MOVEFLAG_short_castling>(move);
        case moveflag::MOVEFLAG_remove_short_castle:
            return do_move<white_to_move, moveflag::MOVEFLAG_remove_short_castle>(move);
        case moveflag::MOVEFLAG_remove_all_castle:
            return do_move<white_to_move, moveflag::MOVEFLAG_remove_all_castle>(move);
        case moveflag::MOVEFLAG_remove_long_castle:
            return do_move<white_to_move, moveflag::MOVEFLAG_remove_long_castle>(move);
        case moveflag::MOVEFLAG_null_move:
            return do_move<white_to_move, moveflag::MOVEFLAG_null_move>(move);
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
    template <bool white_to_move> constexpr inline void remove_castle_flag_if_capture_rook(uint8_t target) {
        if constexpr (white_to_move) {
            if (target == get_castle_from_sq<false, pieces::rook, moveflag::MOVEFLAG_long_castling>()) {
                castleinfo &= ~castling::cast_black_queenside;
            } else if (target == get_castle_from_sq<false, pieces::rook, moveflag::MOVEFLAG_short_castling>()) {
                castleinfo &= ~castling::cast_black_kingside;
            }
        } else {
            if (target == get_castle_from_sq<true, pieces::rook, moveflag::MOVEFLAG_long_castling>()) {
                castleinfo &= ~castling::cast_white_queenside;
            } else if (target == get_castle_from_sq<true, pieces::rook, moveflag::MOVEFLAG_short_castling>()) {
                castleinfo &= ~castling::cast_white_kingside;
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
    template <bool white_to_move, Flag_t flag> RestoreMoveInfo constexpr inline do_move(Move move) {
        Piece_t captured;
        if constexpr (flag != moveflag::MOVEFLAG_null_move) {
            captured = get_piece_at(move.target).get_type();
        } else {
            captured = pieces::none;
        }
        constexpr Piece_t known_moved = []() -> Piece_t {
            if constexpr (flag == moveflag::MOVEFLAG_pawn_double_push || flag == moveflag::MOVEFLAG_pawn_ep_capture || moveflag::is_promotion<flag>())
                return pieces::pawn;
            else if constexpr (flag == moveflag::MOVEFLAG_remove_long_castle || flag == moveflag::MOVEFLAG_remove_short_castle)
                return pieces::rook;
            else if constexpr (flag == moveflag::MOVEFLAG_remove_all_castle || flag == moveflag::MOVEFLAG_long_castling ||
                               flag == moveflag::MOVEFLAG_short_castling)
                return pieces::king;
            else
                return pieces::none;
        }();
        const Piece_t moved = (known_moved != pieces::none) ? known_moved : get_piece_at(move.source).get_type();

        RestoreMoveInfo info = {ply_moves, en_passant_square, castleinfo, captured};
        uint8_t old_ep = en_passant_square;
        en_passant_square = 0;
        assert(turn_color == white_to_move ? pieces::white : pieces::black);
        change_turn(); // Changes turn color from white <-> black.
        //
        if constexpr (flag != moveflag::MOVEFLAG_null_move) {
            if (captured != pieces::none)
                this->ply_moves = 0;
            else if (moved == pieces::pawn)
                this->ply_moves = 0;
            else
                this->ply_moves += 1;

            if constexpr (!white_to_move)
                full_moves += 1;
            assert(get_piece_at(move.source).get_color() == white_to_move ? pieces::white : pieces::black);
            if (captured != pieces::none) {
                remove_piece<!white_to_move>(captured, move.target);
                // Only need to check if a rook was captured SINCE if a piece wasnt captured and
                // we hit a rook square, the castleflag is already removed.
                if (captured == pieces::rook)
                    remove_castle_flag_if_capture_rook<white_to_move>(move.target);
            }

            move_piece<white_to_move>(moved, move.source, move.target);

            if constexpr (flag == moveflag::MOVEFLAG_remove_all_castle || flag == moveflag::MOVEFLAG_short_castling ||
                          flag == moveflag::MOVEFLAG_long_castling) {
                if constexpr (white_to_move)
                    castleinfo &= ~castling::cast_white_mask;
                else
                    castleinfo &= ~castling::cast_black_mask;
            }
            if constexpr (flag == moveflag::MOVEFLAG_remove_long_castle) {
                if constexpr (white_to_move)
                    castleinfo &= ~castling::cast_white_queenside;
                else
                    castleinfo &= ~castling::cast_black_queenside;
            } else if constexpr (flag == moveflag::MOVEFLAG_remove_short_castle) {
                if constexpr (white_to_move)
                    castleinfo &= ~castling::cast_white_kingside;
                else
                    castleinfo &= ~castling::cast_black_kingside;
            }

            if constexpr (flag == moveflag::MOVEFLAG_long_castling || flag == moveflag::MOVEFLAG_short_castling) {
                assert(abs(static_cast<int>(move.source) - static_cast<int>(move.target)) == 2);
                move_piece<white_to_move>(pieces::rook, get_castle_from_sq<white_to_move, pieces::rook, flag>(),
                                          get_castle_to_sq<white_to_move, pieces::rook, flag>());
            }

            if constexpr (flag == moveflag::MOVEFLAG_pawn_double_push) {
                en_passant_square = (move.source + move.target) / 2;
            }

            if constexpr (flag == moveflag::MOVEFLAG_pawn_ep_capture) {
                if constexpr (white_to_move) { // if white to move, the enemy pawn is on square
                                               // - 8
                    remove_piece<!white_to_move>(pieces::pawn, old_ep - 8);
                } else {
                    remove_piece<!white_to_move>(pieces::pawn, old_ep + 8);
                }
            }
            if constexpr (moveflag::is_promotion(flag)) {
                Piece_t tpiece = moveflag::promotion_flag<flag>();
                remove_piece<white_to_move>(pieces::pawn, move.target);
                add_piece<white_to_move>(tpiece, move.target);
            }
        }
        info.delta = make_hash_delta<white_to_move, flag>(move, old_ep, info.castleinfo, moved, captured);
        return info;
    }

    template <bool white_to_move, Piece_t moved, Flag_t flag> constexpr inline uint8_t get_castle_from_sq() const {
        if constexpr (white_to_move) {
            if constexpr (moved == pieces::king) {
                return 4;
            } else {
                if constexpr (flag == moveflag::MOVEFLAG_long_castling)
                    return 0;
                else
                    return 7;
            }
        } else {
            if constexpr (moved == pieces::king) {
                return 60;
            } else {
                if constexpr (flag == moveflag::MOVEFLAG_long_castling)
                    return 56;
                else
                    return 63;
            }
        }
    }
    template <bool white_to_move, Piece_t moved, Flag_t flag> constexpr inline uint8_t get_castle_to_sq() {
        if constexpr (white_to_move) {
            if constexpr (moved == pieces::king) {
                if constexpr (flag == moveflag::MOVEFLAG_long_castling) {
                    return 2;
                } else {
                    return 6;
                }
            } else {
                if constexpr (flag == moveflag::MOVEFLAG_long_castling)
                    return 3;
                else
                    return 5;
            }
        } else {
            if constexpr (moved == pieces::king) {
                if constexpr (flag == moveflag::MOVEFLAG_long_castling) {
                    return 58;
                } else {
                    return 62;
                }
            } else {
                if constexpr (flag == moveflag::MOVEFLAG_long_castling)
                    return 59;
                else
                    return 61;
            }
        }
    }
    template <Flag_t flag> static constexpr Piece_t promo_type() {
        if constexpr (flag == moveflag::MOVEFLAG_promote_queen)
            return pieces::queen;
        else if constexpr (flag == moveflag::MOVEFLAG_promote_rook)
            return pieces::rook;
        else if constexpr (flag == moveflag::MOVEFLAG_promote_bishop)
            return pieces::bishop;
        else if constexpr (flag == moveflag::MOVEFLAG_promote_knight)
            return pieces::knight;
        else
            return pieces::none;
    }

    template <bool white_to_move, Flag_t flag>
    constexpr inline HashDelta make_hash_delta(Move move, uint8_t old_ep, uint8_t old_castle, Piece_t moved, Piece_t captured) {
        constexpr uint8_t us = white_to_move ? pieces::white : pieces::black;
        constexpr uint8_t them = white_to_move ? pieces::black : pieces::white;

        HashDelta d;
        if constexpr (flag == moveflag::MOVEFLAG_null_move) {
            d.old_castle = old_castle;
            d.new_castle = castleinfo;
            d.old_ep = old_ep;
            d.new_ep = en_passant_square;
            return d;
        }

        d.from = move.source;
        d.to = move.target;
        d.moved_piece = us | moved;
        d.placed_piece = d.moved_piece;
        if constexpr (promo_type<flag>() != pieces::none)
            d.placed_piece = us | promo_type<flag>();

        if (captured != pieces::none) {
            d.captured_piece = them | captured;
            d.capture_sq = move.target;
        }
        if constexpr (flag == moveflag::MOVEFLAG_pawn_ep_capture) {
            d.captured_piece = them | pieces::pawn;
            d.capture_sq = white_to_move ? old_ep - 8 : old_ep + 8;
        }
        if constexpr (flag == moveflag::MOVEFLAG_long_castling || flag == moveflag::MOVEFLAG_short_castling) {
            d.rook_piece = us | pieces::rook;
            d.rook_from = get_castle_from_sq<white_to_move, pieces::rook, flag>();
            d.rook_to = get_castle_to_sq<white_to_move, pieces::rook, flag>();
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
        if (info.ep_square != 0) {
            en_passant_square = info.ep_square;
        } else {
            en_passant_square = 0;
        }
        if constexpr (!white_moved)
            full_moves -= 1;
        change_turn();

        ASSUME(move.flag >= 0 && move.flag <= 12);
        switch (move.flag) {
            Piece_t captured, moved;
        case moveflag::MOVEFLAG_silent:
            captured = info.captured;
            moved = get_piece_at(move.target).get_type();
            undo_move<white_moved, moveflag::MOVEFLAG_silent>(move, moved, captured);
            break;
        case moveflag::MOVEFLAG_pawn_ep_capture:
            undo_move<white_moved, moveflag::MOVEFLAG_pawn_ep_capture>(move, pieces::pawn, pieces::none);
            break;
        case moveflag::MOVEFLAG_long_castling:
            undo_move<white_moved, moveflag::MOVEFLAG_long_castling>(move, pieces::king, pieces::none);
            break;
        case moveflag::MOVEFLAG_short_castling:
            undo_move<white_moved, moveflag::MOVEFLAG_short_castling>(move, pieces::king, pieces::none);
            break;
        case moveflag::MOVEFLAG_promote_queen:
            captured = info.captured;
            undo_move<white_moved, moveflag::MOVEFLAG_promote_queen>(move, pieces::pawn, captured);
            break;
        case moveflag::MOVEFLAG_promote_knight:
            captured = info.captured;
            undo_move<white_moved, moveflag::MOVEFLAG_promote_knight>(move, pieces::pawn, captured);
            break;
        case moveflag::MOVEFLAG_promote_bishop:
            captured = info.captured;
            undo_move<white_moved, moveflag::MOVEFLAG_promote_bishop>(move, pieces::pawn, captured);
            break;
        case moveflag::MOVEFLAG_promote_rook:
            captured = info.captured;
            undo_move<white_moved, moveflag::MOVEFLAG_promote_rook>(move, pieces::pawn, captured);
            break;
        case moveflag::MOVEFLAG_null_move:
            if constexpr (!white_moved)
                full_moves += 1;
            break; // do nothing.
        default:
            moved = get_piece_at(move.target).get_type();
            captured = info.captured;
            undo_move<white_moved, moveflag::MOVEFLAG_silent>(move, moved, captured);
            break;
        }
    }

    inline constexpr void undo_move(const RestoreMoveInfo &info, const Move move) {
        if (turn_color == pieces::white)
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
        BB king_bb = get_piece_bb<is_white>(pieces::king);
        uint8_t kingsq = BitBoard::lsb(king_bb);
        BB occ = occupancy();
        if ((movegen::knight_atk(kingsq) & get_piece_bb<!is_white>(pieces::knight)))
            return true;
        if ((movegen::bishop_atk(kingsq, occ) & (get_piece_bb<!is_white>(pieces::bishop) | get_piece_bb<!is_white>(pieces::queen))))
            return true;
        if ((movegen::rook_atk(kingsq, occ) & (get_piece_bb<!is_white>(pieces::rook) | get_piece_bb<!is_white>(pieces::queen))))
            return true;
        if ((movegen::pawn_atk_bb<is_white>(king_bb) & get_piece_bb<!is_white>(pieces::pawn)))
            return true;
        if constexpr (include_king) {
            if ((movegen::king_atk(kingsq) & get_piece_bb<!is_white>(pieces::king)))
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
        BB king_bb = get_piece_bb<is_white>(pieces::king);
        uint8_t kingsq = BitBoard::lsb(king_bb);
        BB occ = occupancy();
        BB checkers = (movegen::knight_atk(kingsq) & get_piece_bb<!is_white>(pieces::knight));
        checkers |= movegen::bishop_atk(kingsq, occ) & (get_piece_bb<!is_white>(pieces::bishop) | get_piece_bb<!is_white>(pieces::queen));
        checkers |= movegen::rook_atk(kingsq, occ) & (get_piece_bb<!is_white>(pieces::rook) | get_piece_bb<!is_white>(pieces::queen));
        checkers |= movegen::pawn_atk_bb<is_white>(king_bb) & get_piece_bb<!is_white>(pieces::pawn);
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
            return get_moves<stype, no_check, is_white>(moves, 0);
        } else {
            BB king_attackers = king_checkers<is_white>();
            if (BitBoard::bb_onebit(king_attackers)) {
                if (king_attackers &
                    (get_piece_bb<!is_white>(pieces::bishop) | get_piece_bb<!is_white>(pieces::rook) | get_piece_bb<!is_white>(pieces::queen))) {
                    return get_moves<stype, slider_check, is_white>(moves, king_attackers);
                } else {
                    return get_moves<stype, single_check, is_white>(moves, king_attackers);
                }
            } else {
                return get_moves<stype, double_check, is_white>(moves, king_attackers);
            }
        }
    }

    template <SearchType stype, check_type ctype, bool is_white> size_t get_moves(std::span<Move> moves, BB king_attackers) {

        uint8_t kingsq = BitBoard::lsb(get_piece_bb<is_white>(pieces::king));
        uint8_t color = is_white ? pieces::white : pieces::black;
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
        add_moves<is_white, pieces::king, stype>(moves, num_moves, to_squares, kingsq);
        // No need to test for move legality.
        if constexpr (ctype.two_checks) {
            return num_moves;
        } else { // In case of check, valid moves are: Move king, block the checker if a ray piece, or capture the piece.
            BB occ = friendly_bb | enemy_bb;
            BB queen_bb = get_piece_bb<is_white>(pieces::queen);
            BB bishop_bb = get_piece_bb<is_white>(pieces::bishop);
            BB rook_bb = get_piece_bb<is_white>(pieces::rook);
            BB pawn_bb = get_piece_bb<is_white>(pieces::pawn);
            BB knight_bb = get_piece_bb<is_white>(pieces::knight);
            BB ep_bb = en_passant_square ? BitBoard::one_high(en_passant_square) : 0;

            // Compute pins
            BB enemy_rooks = get_piece_bb<!is_white>(pieces::rook) | get_piece_bb<!is_white>(pieces::queen);
            BB enemy_bishops = get_piece_bb<!is_white>(pieces::bishop) | get_piece_bb<!is_white>(pieces::queen);
            BB rook_pinmask = 0, bishop_pinmask = 0;
            if (enemy_rooks) {
                BB rook_xraymask = magic::get_rook_xray_atk_bb(kingsq, occ);
                BB pinning_rooks = enemy_rooks & rook_xraymask;
                BB pinrooktemp = pinning_rooks;
                BitLoop(pinrooktemp) {
                    uint8_t pinnerloc = BitBoard::lsb(pinrooktemp);
                    rook_pinmask |= rect_lookup[kingsq][pinnerloc];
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
                    bishop_pinmask |= rect_lookup[kingsq][pinnerloc];
                }
            }
            BB pinned = rook_pinmask | bishop_pinmask;
            pininfo pi = {kingsq, pinned};

            // In the movegenerator, if the piece to be moved is on the rook or bishop pin mask,
            // then need to obtain the rectangular mask on which it is allowed to move.
            // This can be done by popping bits in the pinning_rooks BB / pinning_bishops BB, checking if this BB is between this piece and the king.
            // If it is, the piece is only allowed to move between king and the pinee.
            BB checker_mask = ~0;
            const std::array<BB, 64> &rect_lookup_k = rect_lookup[pi.kingloc];
            if constexpr (ctype.slider_check)
                checker_mask = rect_lookup_k[BitBoard::lsb(king_attackers)]; // Allowed to go in between, or to capture
            else if constexpr (ctype.one_check)
                checker_mask = king_attackers; // allowed to capture.
            BB allowed = get_allowed_bb<pieces::none, stype>(enemy_bb, ep_bb);
            gen_add_all_moves<pieces::queen, stype, ctype, is_white>(moves, num_moves, queen_bb, friendly_bb, enemy_bb, checker_mask, allowed, pi, ep_bb,
                                                                     king_attackers);
            gen_add_all_moves<pieces::bishop, stype, ctype, is_white>(moves, num_moves, bishop_bb, friendly_bb, enemy_bb, checker_mask, allowed, pi, ep_bb,
                                                                      king_attackers);
            gen_add_all_moves<pieces::rook, stype, ctype, is_white>(moves, num_moves, rook_bb, friendly_bb, enemy_bb, checker_mask, allowed, pi, ep_bb,
                                                                    king_attackers);
            gen_add_all_moves<pieces::knight, stype, ctype, is_white>(moves, num_moves, knight_bb, friendly_bb, enemy_bb, checker_mask, allowed, pi, ep_bb,
                                                                      king_attackers);

            gen_pawn_moves<stype, ctype, is_white>(moves, num_moves, pawn_bb, friendly_bb, enemy_bb, checker_mask, pi, ep_bb, king_attackers);

            return num_moves;
        }
    }
    template <Piece_t ptype, SearchType s_type> BB get_allowed_bb(BB enemy_bb, BB ep_bb) {
        BB allowed = 0;
        if constexpr (s_type.gen_quiet()) {
            // contains all moves which are not captures or promotions.
            if constexpr (ptype != pieces::pawn)
                allowed |= ~enemy_bb;
            else
                allowed |= ~(enemy_bb | topbot | ep_bb);
        }
        if constexpr (s_type.gen_captures()) {
            if constexpr (ptype == pieces::pawn) {
                allowed |= (enemy_bb | ep_bb) & (~topbot);
                // do not allow promotion to last rank even if its a capture.
            } else {
                allowed |= enemy_bb;
            }
        }
        if constexpr ((ptype == pieces::pawn) && (s_type.gen_all_promotions() || s_type.gen_queen_promotions())) {
            allowed |= topbot;
            // pushes and captures to last rank.
        }
        return allowed;
    }

    /**
     * @brief Helper function for SEE. Gets attacking piece of color which is worth the least
     pawn -> bishop-> knight -> rook -> queen -> king
     * For SEE, this cannot en passant, since the previous move was a capture.
     * This does NOT check for move legality except for king move legality.
     * @param to_sq
     * @return Move
     */
    template <bool is_white, Piece_t p = pieces::pawn> std::optional<Move> get_smallest_attacking_move(uint8_t to_sq) {
        if constexpr (p == pieces::none) {
            return std::nullopt;
        } else if constexpr (p == pieces::king) {
            uint8_t kingloc = BitBoard::lsb(get_piece_bb<is_white>(pieces::king));
            BB king_atk = movegen::king_atk(kingloc) & ~(get_atk_bb<!is_white, false>());
            if ((king_atk & BitBoard::one_high(to_sq)) > 0) {
                return Move(kingloc, to_sq);
            }
            return std::nullopt;

        } else {
            BB occ = occupancy();
            BB atk;
            if constexpr (p == pieces::pawn) {
                atk = movegen::get_atk_bb<p, !is_white>(to_sq, occ);
            } else {
                atk = movegen::get_atk_bb<p, is_white>(to_sq, occ);
            }
            BB overlap = atk & get_piece_bb<is_white>(p);
            if (overlap > 0) {
                uint8_t from = BitBoard::lsb(overlap);
                if constexpr (p == pieces::pawn)
                    return Move(from, to_sq, NotationInterface::row(to_sq) % 7 == 0 ? moveflag::MOVEFLAG_promote_queen : moveflag::MOVEFLAG_silent);
                else
                    return Move(from, to_sq);
            }
            return get_smallest_attacking_move<is_white, static_cast<Piece_t>(p - 1)>(to_sq);
        }
    }
    /**
     * @brief Changes whose turn it is: white <-> black. Only the turn_color parameter
     * is changed.
     *
     */
    void change_turn() {
        turn_color ^= pieces::color_mask;
    } // Xor with color mask to change
      // color.

    void reset() {
        castleinfo = err_val8;
        turn_color = err_val8;
        en_passant_square = 0;
        check = 0;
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

    inline Piece get_piece_at(uint8_t row, uint8_t col) const { return get_piece_at(NotationInterface::idx(row, col)); }

    inline Piece get_piece_at(uint8_t square) const {
        ASSUME(square < 64);
        return game_board[square];
    }

    bool is_square_empty(uint8_t square) const;

    uint8_t get_square_color(uint8_t square) const;

    void clear_board();

    /**
     * @brief Computes if a move acting on this board state would leave the king of a
     * certain color in check.
     *
     * @param[in] candidate candidate move to check if it leaves the king in check
     * @param[in] king_color color of king to check if is in check
     * @return boolean if king is in check or not
     */
    bool does_move_check(const Move candidate, const uint8_t king_color);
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
    template <bool is_white> inline constexpr uint8_t get_num_pieces(Piece_t p) const { return BitBoard::bitcount(get_piece_bb<is_white>(p)); }
    void print_piece_loc() const;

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
            occ &= ~(get_piece_bb<!for_white>(pieces::king));
        BB queen_bb = get_piece_bb<for_white>(pieces::queen);
        BB bishop_bb = get_piece_bb<for_white>(pieces::bishop);
        BB rook_bb = get_piece_bb<for_white>(pieces::rook);
        BB pawn_bb = get_piece_bb<for_white>(pieces::pawn);
        BB king_bb = get_piece_bb<for_white>(pieces::king);
        BB knight_bb = get_piece_bb<for_white>(pieces::knight);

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
    template <bool is_white> constexpr inline BB get_piece_bb(Piece_t p) const {
        ASSUME(p <= pieces::pawn);
        return color_bb[is_white] & piece_bb[p];
    }
    /**
     * @brief Gets piece bitboard compile time.
     * @tparam pval [Value of piece]
     * @return Bitboard of piece
     */
    constexpr inline BB get_piece_bb(Piece_t p, uint8_t col) const {
        if (col == pieces::white)
            return get_piece_bb<true>(p);
        else
            return get_piece_bb<false>(p);
    }
    constexpr inline BB get_piece_bb(Piece_t p) const { return piece_bb[p]; }
    /**
     * @brief Gets number of pieces of a type and color on the board.
     *
     * @tparam Piece_t piece type
     * @tparam is_white flag if white or not
     * @return Number of pieces
     */
    template <Piece_t piece, bool is_white> constexpr inline uint8_t get_piece_cnt() const { return BitBoard::bitcount(get_piece_bb<is_white>(piece)); }

    constexpr inline BB occupancy() const { return occupancy<true>() | occupancy<false>(); }
    template <bool is_white> constexpr inline BB occupancy() const {
        if constexpr (is_white)
            return color_bb[1];
        else
            return color_bb[0];
    }
    /**
     * @brief Gets piece mobility for a given piece type. Excludes squares if they are targeted by the same piece.
     *  I.e. to knights going to the same square is only counted once.
     * @tparam Piece_t piece type
     * @tparam omit_pawn_controlled flag if we should omit squares controlled by enemy
     * pawns from the mobility count
     * @tparam is_white flag if piece to check is white or not
     * @return number of squares piece of this type and color can move to.
     */
    template <Piece_t pval, bool omit_pawn_controlled, bool is_white>
    constexpr int get_piece_mobility(BB enemy_pawn_atk_bb) const { // TODO: Add EP squares, add castling.
        BB piece_bb = get_piece_bb<is_white>(pval);
        int mobility = 0;
        BB occ = occupancy();
        BB friendly = occupancy<is_white>();
        if constexpr (omit_pawn_controlled) {
            BitLoop(piece_bb) {
                uint8_t sq = BitBoard::lsb(piece_bb);
                BB piece_atk_bb = movegen::get_atk_bb<pval, is_white>(sq, occ) & ~(friendly | enemy_pawn_atk_bb);
                mobility += BitBoard::bitcount(piece_atk_bb);
            }
        } else {
            BitLoop(piece_bb) {
                uint8_t sq = BitBoard::lsb(piece_bb);
                BB piece_atk_bb = movegen::get_atk_bb<pval, is_white>(sq, occ) & ~friendly;
                mobility += BitBoard::bitcount(piece_atk_bb);
            }
        }
        return mobility;
    }
    template <bool is_white> bool has_pawn_promotion() const {
        BB possible_pawn_promos = movegen::pawn_moves<is_white>(get_piece_bb<is_white>(pieces::pawn) & get_pawn_pre_promote_rank<is_white>(),
                                                                occupancy<is_white>(), occupancy<!is_white>(), 0x0);
        return possible_pawn_promos > 0;
    }

  protected:
    // gets rank that pawn promotes on.
    template <bool is_white> int get_pawn_promote_rank() const {
        if constexpr (is_white)
            return 7;
        else
            return 0;
    }
    /**
     * @brief Get the the rank of pawn promotion one square before
     *
     * @tparam is_white
     * @return int
     */
    template <bool is_white> int get_pawn_pre_promote_rank() const {
        if constexpr (is_white)
            return 6;
        else
            return 1;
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
    template <bool is_white, Piece_t type, SearchType stype> void add_moves(std::span<Move> moves, size_t &num_moves, uint64_t to_bb, const uint8_t from) {
        constexpr uint8_t friendly_longsq = is_white ? 0 : 56;
        constexpr uint8_t friendly_shortsq = is_white ? 7 : 63;
        BitLoop(to_bb) {
            uint8_t lsb = BitBoard::lsb(to_bb);
            Flag_t flag = moveflag::MOVEFLAG_silent;
            if constexpr (type == pieces::pawn) {
                if (NotationInterface::row(lsb) == get_pawn_promote_rank<is_white>()) {
                    constexpr uint8_t col = is_white ? pieces::white : pieces::black;
                    if constexpr (stype.gen_all_promotions()) {
                        for (uint8_t ptype : pieces::promote_types)
                            moves[num_moves++] = Move(from, lsb, Piece(ptype | col));
                    } else if constexpr (stype.gen_queen_promotions()) {
                        moves[num_moves++] = Move(from, lsb, Piece(pieces::queen | col));
                    }

                    // flag set automatically in move constructor.
                    continue;
                } else {
                    if (lsb == en_passant_square) {
                        flag = moveflag::MOVEFLAG_pawn_ep_capture;
                        // Need to check for if move is legal or not.
                        Move testmove = Move(from, lsb, flag);
                        auto info = do_move<is_white, moveflag::MOVEFLAG_pawn_ep_capture>(testmove);
                        bool iskingcheck = king_checked<is_white>();
                        undo_move<is_white>(info, testmove);
                        if (iskingcheck)
                            continue;

                    } else if (abs(static_cast<int>(from) - static_cast<int>(lsb)) == 16) {
                        flag = moveflag::MOVEFLAG_pawn_double_push;
                    }
                }
            } else if constexpr (type == pieces::king) {
                if (lsb - from == 2) {
                    flag = moveflag::MOVEFLAG_short_castling;
                } else if (from - lsb == 2) {
                    flag = moveflag::MOVEFLAG_long_castling;
                } else if (from == get_castle_from_sq<is_white, pieces::king, moveflag::MOVEFLAG_long_castling>()) {
                    flag = moveflag::MOVEFLAG_remove_all_castle;
                }
            } else if constexpr (type == pieces::rook) {
                if (from == friendly_longsq)
                    flag = moveflag::MOVEFLAG_remove_long_castle;
                else if (from == friendly_shortsq)
                    flag = moveflag::MOVEFLAG_remove_short_castle;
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
    template <Piece_t ptype, SearchType stype, check_type ctype, bool is_white>
    void gen_add_all_moves(std::span<Move> moves, size_t &num_moves, uint64_t piece_bb, const uint64_t friendly_bb, const uint64_t enemy_bb,
                           const BB checker_mask, const BB allowed, const pininfo pi, const uint64_t ep_bb, const BB king_attacker) {
        static_assert(ptype != pieces::pawn, "Use the dedicated pawn function");
        const BB pinned = pi.pinned;
        if constexpr (ptype == pieces::knight)
            piece_bb &= ~pinned;

        BitLoop(piece_bb) {
            uint8_t sq = BitBoard::lsb(piece_bb);
            BB to_sqs = to_squares<ptype, is_white>(sq, friendly_bb, enemy_bb, ep_bb, castleinfo);
            to_sqs &= allowed;
            if constexpr (ctype.one_check || ctype.slider_check)
                to_sqs &= checker_mask;
            if (pinned & (1ULL << sq)) // if pc pinned
                to_sqs &= line_lookup[pi.kingloc][sq];
            add_moves<is_white, ptype, stype>(moves, num_moves, to_sqs, sq);
        }
    }

    template <bool w> static constexpr int D_PUSH = w ? 8 : -8;
    template <bool w> static constexpr int D_WEST = w ? 7 : -9;
    template <bool w> static constexpr int D_EAST = w ? 9 : -7;
    template <bool w> static constexpr BB RANK3 = w ? masks::bottom << 16 : masks::top >> 16; // rank the pawns land on after a single push

    template <bool w, SearchType stype, bool promo, Flag_t flag = moveflag::MOVEFLAG_silent>
    void emit_pawn(std::span<Move> moves, size_t &num_moves, BB to_bb, int delta) {
        BitLoop(to_bb) {
            uint8_t to = BitBoard::lsb(to_bb);
            uint8_t from = to - delta;
            if constexpr (!promo) {
                moves[num_moves++] = Move(from, to, flag);
            } else if constexpr (stype.gen_all_promotions()) { // pass stype as a template param
                moves[num_moves++] = Move(from, to, moveflag::MOVEFLAG_promote_queen);
                moves[num_moves++] = Move(from, to, moveflag::MOVEFLAG_promote_rook);
                moves[num_moves++] = Move(from, to, moveflag::MOVEFLAG_promote_bishop);
                moves[num_moves++] = Move(from, to, moveflag::MOVEFLAG_promote_knight);
            } else {
                moves[num_moves++] = Move(from, to, moveflag::MOVEFLAG_promote_queen);
            }
        }
    }

    template <SearchType stype, check_type ctype, bool is_white>
    void gen_pawn_moves(std::span<Move> moves, size_t &num_moves, BB pawns, BB friendly, BB enemy, BB checker_mask, const pininfo pi, BB ep_bb,
                        BB king_attackers) {
        BB pinned = pi.pinned;
        BB free_pawns = pawns & ~pinned;
        BB empty = ~(friendly | enemy);

        BB push1 = movegen::pawn_push_up<is_white>(free_pawns) & empty;
        BB push2 = movegen::pawn_push_up<is_white>(push1 & RANK3<is_white>) & empty;
        BB west = movegen::pawn_cap_west<is_white>(free_pawns) & enemy;
        BB east = movegen::pawn_cap_east<is_white>(free_pawns) & enemy;
        // (Ep handled seperately)
        if constexpr (ctype.one_check || ctype.slider_check) {
            push1 &= checker_mask;
            push2 &= checker_mask;
            west &= checker_mask;
            east &= checker_mask;
        }

        constexpr bool promos = stype.gen_all_promotions() || stype.gen_queen_promotions();
        if constexpr (stype.gen_quiet()) {
            emit_pawn<is_white, stype, false>(moves, num_moves, push1 & ~topbot, D_PUSH<is_white>);
            emit_pawn<is_white, stype, false, moveflag::MOVEFLAG_pawn_double_push>(moves, num_moves, push2, 2 * D_PUSH<is_white>);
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
            uint8_t sq = BitBoard::lsb(pp);
            BB to = movegen::pawn_moves<is_white>(BitBoard::one_high(sq), friendly, enemy, 0);
            to &= line_lookup[pi.kingloc][sq] & get_allowed_bb<pieces::pawn, stype>(enemy, 0);
            // we handle ep explicitly later.
            if constexpr (ctype.one_check || ctype.slider_check)
                to &= checker_mask;
            add_moves<is_white, pieces::pawn, stype>(moves, num_moves, to, sq);
        }

        // en passant.
        if constexpr (stype.gen_captures()) {
            if (ep_bb)
                gen_ep<is_white, ctype>(moves, num_moves, pawns, friendly, enemy, ep_bb, pi.kingloc, king_attackers);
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
    template <bool is_white, check_type ctype>
    void gen_ep(std::span<Move> moves, size_t &num_moves, BB pawns, BB friendly, BB enemy, BB ep_bb, uint8_t ksq, BB king_attacker) {
        const BB captured = is_white ? ep_bb >> 8 : ep_bb << 8; // pawn being captured in ep

        if constexpr (ctype.one_check)
            if (!(king_attacker & captured))
                return; // if king is attacked and its not this piece, the ep is useless

        BB attackers = pawns & movegen::pawn_atk_bb<!is_white>(ep_bb);
        uint8_t to = BitBoard::lsb(ep_bb);

        BitLoop(attackers) {
            uint8_t from = BitBoard::lsb(attackers);
            Move testmove = Move(from, to, moveflag::MOVEFLAG_pawn_ep_capture);
            auto info = do_move<is_white, moveflag::MOVEFLAG_pawn_ep_capture>(testmove);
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
    template <Piece_t ptype, bool is_white> BB to_squares(uint8_t sq, BB friendly_bb, BB enemy_bb, BB ep_bb, uint8_t castleinfo) const {
        BB piece_bb = BitBoard::one_high(sq);
        BB to_squares;
        if constexpr (ptype == pieces::pawn) {
            to_squares = movegen::pawn_moves<is_white>(piece_bb, friendly_bb, enemy_bb, ep_bb);
        } else if constexpr (ptype == pieces::bishop) {
            to_squares = movegen::bishop_moves_sq(sq, friendly_bb, enemy_bb);
        } else if constexpr (ptype == pieces::knight) {
            to_squares = movegen::knight_moves(sq, friendly_bb);
        } else if constexpr (ptype == pieces::rook) {
            to_squares = movegen::rook_moves_sq(sq, friendly_bb, enemy_bb);
        } else if constexpr (ptype == pieces::queen) {
            to_squares = movegen::queen_moves_sq(sq, friendly_bb, enemy_bb);
        } else if constexpr (ptype == pieces::king) {
            static_assert(ptype != ptype, "Not handled here.");
        }
        return to_squares;
    }
    /**
     * @brief Handles moving piece on bitboard.
     * board.
     *
     * @param[in] from index of from square
     * @param[in] to index of to square
     */
    template <bool is_white> constexpr inline void bb_move(Piece_t p, const uint8_t from, const uint8_t to) {
        assert(p <= pieces::pawn);
        ASSUME(from < 64);
        ASSUME(to < 64);
        ASSUME(p <= pieces::pawn);
        BB change = BitBoard::one_high(from) | BitBoard::one_high(to);

        piece_bb[p] ^= change;
        color_bb[is_white] ^= change;
    }
    /**
     * @brief Handles removing piece on bitboard.
     * before removing piece on board.
     *
     * @param[in] sq index of square to remove piece from
     * @param[in] piece to add
     */
    template <bool is_white> constexpr inline void bb_remove(Piece_t p, const uint8_t sq) {
        ASSUME(sq < 64);
        ASSUME(p <= pieces::pawn);
        BB bb = BitBoard::one_high(sq);
        piece_bb[p] &= ~bb;
        color_bb[is_white] &= ~bb;
    }
    /**
     * @brief Handles moving piece on bitboard.
     * board.
     *
     * @param[in] from index of from square
     * @param[in] piece to add
     */
    template <bool is_white> constexpr inline void bb_add(Piece_t p, const uint8_t sq) {
        ASSUME(sq < 64);
        ASSUME(p <= pieces::pawn);
        BB bb = BitBoard::one_high(sq);
        piece_bb[p] |= bb;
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
    template <bool white_moved, Flag_t flag> constexpr void undo_move(const Move move, Piece_t moved, Piece_t captured) {
        if constexpr (moveflag::is_promotion(flag)) {
            add_piece<white_moved>(pieces::pawn, move.source);
            remove_piece<white_moved>(moveflag::promotion_flag<flag>(), move.target);
        } else {
            move_piece<white_moved>(moved, move.target, move.source);
        }
        if constexpr (flag == moveflag::MOVEFLAG_pawn_ep_capture) {
            if constexpr (white_moved) // if white to move, the enemy pawn was on square - 8
                add_piece<!white_moved>(pieces::pawn, move.target - 8);
            else
                add_piece<!white_moved>(pieces::pawn, move.target + 8);

        } else if (captured != pieces::none) {
            // If capture: restore captured piece
            add_piece<!white_moved>(captured, move.target);
        }

        if constexpr (flag == moveflag::MOVEFLAG_long_castling) {
            move_piece<white_moved>(pieces::rook, get_castle_to_sq<white_moved, pieces::rook, moveflag::MOVEFLAG_long_castling>(),
                                    get_castle_from_sq<white_moved, pieces::rook, moveflag::MOVEFLAG_long_castling>());
        }
        if constexpr (flag == moveflag::MOVEFLAG_short_castling) {
            move_piece<white_moved>(pieces::rook, get_castle_to_sq<white_moved, pieces::rook, moveflag::MOVEFLAG_short_castling>(),
                                    get_castle_from_sq<white_moved, pieces::rook, moveflag::MOVEFLAG_short_castling>());
        }
    }
};
#endif
