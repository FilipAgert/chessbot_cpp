#include "core/zobrist.h"
#include "coordinate.h"
#include "core/color.h"
#include "core/piece.h"

ZobroistHasher::ZobroistHasher() {
    initialize_engine();
    randomize_local_vars();
}
const ZobroistHasher &ZobroistHasher::instance() {
    static const ZobroistHasher inst{};
    return inst;
}
void ZobroistHasher::initialize_engine() {
    std::random_device sd;
    engine.seed(sd());
}
uint64_t ZobroistHasher::rand_uint64_t() { return generator(engine); }
void ZobroistHasher::randomize_local_vars() {
    for (int p = 0; p < 12; p++) {
        for (int sq = 0; sq < 64; sq++) {
            piece_numbers[p][sq] = rand_uint64_t();
        }
    }
    for (int i = 0; i < 16; i++) {
        castle_numbers[i] = rand_uint64_t();
    }
    for (int i = 0; i < 8; i++) {
        ep_numbers[i] = rand_uint64_t();
    }
    black_number = rand_uint64_t();
}
template <PieceType p, bool is_white> void ZobroistHasher::hash_piece(uint64_t &hash, const Board &board) const {
    BB piece_bb = board.get_piece_bb<is_white>(p);
    constexpr uint8_t key = piece_key<p, is_white>();
    BitLoop(piece_bb) {
        uint8_t LSB = BitBoard::lsb(piece_bb);
        uint64_t rand = piece_numbers[key][LSB];
        hash ^= rand;
    }
}
template <PieceType p> void ZobroistHasher::hash_both_piece(uint64_t &hash, const Board &board) const {
    hash_piece<p, true>(hash, board);
    hash_piece<p, false>(hash, board);
}
void ZobroistHasher::hash_ep(uint64_t &hash, const Board &board) const {
    if (board.is_en_passant()) {
        File ep_file = board.get_en_passant_square().file();
        hash ^= ep_numbers[ep_file.file];
    }
}
uint64_t ZobroistHasher::hash_board(const Board &board) const {
    uint64_t hash = 0;
    hash_both_piece<PieceType::KING>(hash, board);
    hash_both_piece<PieceType::QUEEN>(hash, board);
    hash_both_piece<PieceType::ROOK>(hash, board);
    hash_both_piece<PieceType::BISHOP>(hash, board);
    hash_both_piece<PieceType::KNIGHT>(hash, board);
    hash_both_piece<PieceType::PAWN>(hash, board);
    hash_ep(hash, board);
    hash_castle(hash, board);
    hash_turn(hash, board);
    return hash;
};
// Maps a full piece value (color | type) to the index used in piece_numbers.
static constexpr uint8_t key_of(Piece piece) {
    if (piece.v == Piece::NONE)
        return 0;

    uint8_t col_offset = piece.color() == Color::BLACK ? 6 : 0;
    return col_offset + piece.type().v - 1;
}
uint64_t ZobroistHasher::pawn_delta(const HashDelta &delta) const {
    uint64_t h = 0;
    if (delta.moved_piece.type() == PieceType::PAWN)
        h ^= piece_numbers[key_of(delta.moved_piece)][delta.from.square];
    if (delta.captured_piece.type() == PieceType::PAWN)
        h ^= piece_numbers[key_of(delta.captured_piece)][delta.capture_sq.square];
    if (delta.placed_piece.type() == PieceType::PAWN)
        h ^= piece_numbers[key_of(delta.placed_piece)][delta.to.square];
    return h;
}
uint64_t ZobroistHasher::delta(const HashDelta &d) const {
    uint64_t h = 0;
    h = black_number; // turn flips every move
    if (d.moved_piece != Piece::NONE)
        h ^= piece_numbers[key_of(d.moved_piece)][d.from.square];
    if (d.placed_piece != Piece::NONE)
        h ^= piece_numbers[key_of(d.placed_piece)][d.to.square];
    if (d.captured_piece != Piece::NONE)
        h ^= piece_numbers[key_of(d.captured_piece)][d.capture_sq.square];
    if (d.rook_piece != Piece::NONE) {
        uint8_t rk = key_of(d.rook_piece);
        h ^= piece_numbers[rk][d.rook_from.square] ^ piece_numbers[rk][d.rook_to.square];
    }
    h ^= castle_numbers[d.old_castle] ^ castle_numbers[d.new_castle];
    if (d.old_ep != Square::A1)
        h ^= ep_numbers[d.old_ep.file().file];
    if (d.new_ep != Square::A1)
        h ^= ep_numbers[d.new_ep.file().file];
    return h;
}
void ZobroistHasher::hash_castle(uint64_t &hash, const Board &board) const { hash ^= castle_numbers[board.get_castling()]; }
void ZobroistHasher::hash_turn(uint64_t &hash, const Board &board) const {
    if (board.get_turn_color() == Color::BLACK) {
        hash ^= black_number;
    }
}

template void ZobroistHasher::hash_both_piece<PieceType::PAWN>(uint64_t &hash, const Board &) const;