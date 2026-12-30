#include "tables/kpk.h"
#include "core/coordinate.h"
#include "types.h"
#include "core/bitboard.h"
namespace Tables{
    enum class KPKResult: uint8_t{WIN, DRAW};
    static constexpr int PAWN_UNIQUE = (64-16)/2;
    static constexpr int NUM_ENTRIES = 64*64*2*PAWN_UNIQUE;
    static constexpr int BATCHED_NUM_ENTRIES = NUM_ENTRIES / 8;
    struct BatchedResult{
        KPKResult r1:1;
        KPKResult r2:1;
        KPKResult r3:1;
        KPKResult r4:1;
        KPKResult r5:1;
        KPKResult r6:1;
        KPKResult r7:1;
        KPKResult r8:1;
        inline KPKResult get(int key) const{
            switch (key % 8) {
                case 0:
                    return r1;
                case 1:
                    return r2;
                case 2:
                    return r3;
                case 3:
                    return r4;
                case 4:
                    return r5;
                case 5:
                    return r6;
                case 6:
                    return r7;
                case 7:
                    return r8;
                default:
                    __builtin_unreachable();
            }
        }
        inline void set(int key, KPKResult value){
            switch (key % 8) {
                case 0:
                    r1 = value;
                    break;
                case 1:
                    r2 = value;
                    break;
                case 2:
                    r3 = value;
                    break;
                case 3:
                    r4 = value;
                    break;
                case 4:
                    r5 = value;
                    break;
                case 5:
                    r6 = value;
                    break;
                case 6:
                    r7 = value;
                    break;
                case 7:
                    r8 = value;
                    break;
                default:
                    __builtin_unreachable();
            }
        }
    };        
    using DataArr = std::array<BatchedResult, BATCHED_NUM_ENTRIES>;

        
    /**
        * @brief Pawn key using symmetry left/right.
        * 
        * @param wpawn 
        * @return int 
        */
    inline int pawn_key(Square wpawn) {
        assert(wpawn.square > 7);
        assert(wpawn.square < Square::A8);
        Rank r= wpawn.rank();
        File f = wpawn.file();
        return (r.rank-1) * 4 + f.file;
    }
    inline int key(Square wking, Square bking, Square wpawn, bool white_to_move){
        if (static_cast<int>(wpawn.file().file) > 3) {
            wking = Square(wking.square ^ 7);
            bking = Square(bking.square ^ 7);
            wpawn = Square(wpawn.square ^ 7);
        }
        return wking.square * 64 * PAWN_UNIQUE * 2 + bking.square * PAWN_UNIQUE * 2
            + static_cast<int>(white_to_move) * PAWN_UNIQUE + pawn_key(wpawn);
    }

    struct BoardSetup{
        Square wking, bking, wpawn;
        bool is_white;


    };

    BoardSetup from_idx(int key){
        int pawn = key%PAWN_UNIQUE;
        File pf(static_cast<File::Fl>(pawn%4));
        Rank pr(static_cast<Rank::R>(pawn/4+1));
        Square wpawn(pf,pr);

        key = key / PAWN_UNIQUE;
        bool white_to_move = static_cast<bool>(key % 2);
        key = key/2;
        Square bking(key%64);
        key = key/64;
        assert(key < 64);
        Square wking(key%64);

        return BoardSetup{.wking=wking, .bking=bking, .wpawn=wpawn, .is_white=white_to_move};
    }

    Board as_board(Square wking, Square bking, Square piece, PieceType piece_t, bool is_white){
        Board test;
        test.clear_board();
        test.add_piece<true>(PieceType::KING, wking);
        test.add_piece<true>(piece_t, piece);
        test.add_piece<false>(PieceType::KING, bking);
        if(test.get_turn_color() == Color::WHITE && !is_white)
            test.change_turn();
        return test;
    }

    DataArr compute_table(){
        enum ComputationStatus{WIN, DRAW, UNDECIDED};
        std::array<ComputationStatus, NUM_ENTRIES> work;
        work.fill(UNDECIDED);
        std::array<Move, 64> move_work_arr;
        auto illegal_pos = [] (Square wking, Square bking, Square wpawn){
            if (wking.adjacent(bking))
                return true;
            if (wpawn == wking || wpawn == bking || wking == bking)
                return true;

            return false;
        };
        while(true){
            int num_changes = 0;
            for(int i = 0; i < NUM_ENTRIES; i++){
                if (work[i] != UNDECIDED)
                    continue;
                BoardSetup s = from_idx(i);
                if (illegal_pos(s.wking, s.bking, s.wpawn))
                    continue;


                ComputationStatus res = UNDECIDED;
                if (!s.is_white){
                    // black can capture pawn: draw
                    if (s.wpawn.adjacent(s.bking) && !s.wpawn.adjacent(s.wking)){
                        res = DRAW;
                    } else {
                        Board board = as_board(s.wking, s.bking, s.wpawn, PieceType::PAWN,false);
                        bool king_checked = board.king_checked<false>();
                        int num_moves = board.get_moves<full_search, false>(move_work_arr, king_checked);

                        if (num_moves == 0 && king_checked){
                            res=WIN;
                        } else if (num_moves == 0){
                            res=DRAW;
                        } else{
                            bool any_undecided = false;
                            for (int m = 0; m < num_moves; m++){
                                Move move = move_work_arr[m];
                                Square bking = move.to();
                                int moved_key = key(s.wking, bking, s.wpawn, true);
                                ComputationStatus stat = work.at(moved_key);
                                if (stat == DRAW){
                                    res=DRAW;
                                    break;
                                } else if (stat == UNDECIDED){
                                    any_undecided = true;
                                }
                            }
                            if (res == UNDECIDED && !any_undecided){
                                res = WIN; // white wins: No draw and no undecided => win
                            }
                        }
                    }
                }
                else{ // white turn
                    if (s.wpawn.rank() == Rank::SEVENTH){
                        Square promo = Square(s.wpawn.file(), s.wpawn.rank().next_rank());
                        // if it's the turn of white, 
                        if (!promo.adjacent(s.bking) && (!(promo == s.wking) || ! (promo ==s.bking) )){
                            // promo square can not be directly captured by black
                            // need to check promotion does not cause stalemate...
                            Board board = as_board(s.wking, s.bking, promo, PieceType::QUEEN, false);
                            bool king_checked = board.king_checked<false>();
                            if (board.get_moves<full_search,false>(move_work_arr, king_checked))
                                res = WIN;
                            else if (king_checked)
                                res=WIN; // promotion => checkmate
                            // else
                            //     res = DRAW; // promotion => stalemate
                            // since it's white turn, they could choose NOT to promote, therefore not causing stalemate.
                            
                        }
                        // this path its adjacent to black king & white king
                        else if (promo.adjacent(s.wking) && promo.adjacent(s.bking)){ 
                            // we guarantee a promotion. queen can not be recaptured since white king is there.
                            // stalemate can not happen since a queen promotion guarantees a check.
                            res = WIN;
                        }
                    }

                    if (res == UNDECIDED){
                        Board board = as_board(s.wking, s.bking, s.wpawn, PieceType::PAWN,true);
                        bool king_checked = board.king_checked<true>();
                        int num_moves = board.get_moves<full_search, true>(move_work_arr, king_checked);
                        assert(!king_checked);

                        if (num_moves == 0){
                            res=DRAW;
                        } else{
                            bool any_undecided = false;
                            bool any_non_promo = false;
                            for (int m = 0; m < num_moves; m++){
                                Square wking = s.wking;
                                Square wpawn = s.wpawn;
                                Move move = move_work_arr[m];
                                Square from = move.from();
                                if (from == wking)
                                    wking = move.to();
                                else if (from == wpawn){
                                    wpawn = move.to();
                                    if (move.to().rank() == Rank::EIGHT)
                                    // to be here, the promo square must be adjacent to black king but not white king: 
                                    // draw if we make this move. it would not be made.
                                        continue;
                                }
                                else{
                                    assert(false);
                                }
                                any_non_promo = true;
                                
                                int moved_key = key(wking, s.bking, wpawn, false);
                                ComputationStatus stat = work.at(moved_key);
                                if (stat == WIN){
                                    res=WIN;
                                    break;
                                } else if (stat == UNDECIDED){
                                    any_undecided = true;
                                }
                            }
                            if (res == UNDECIDED && (!any_undecided || !any_non_promo)){
                                res = DRAW; // DRAW: no win and no undecided => draw
                            }
                        }
                    }
                }


                if (res != UNDECIDED){
                    num_changes++;
                    work[i] = res;
                }
            }

            if (num_changes == 0){
                break;
            }
        }

        // now everything is computed. Verification pass: all undecideds must be illegal positions.
        std::array<BatchedResult, BATCHED_NUM_ENTRIES> res;
        for(int i = 0, key=0; i < BATCHED_NUM_ENTRIES; i++){
            BatchedResult batched;
            for(int bi = 0; bi < 8; bi++, key++){
                if (work[key] != UNDECIDED){
                    KPKResult r = KPKResult::DRAW;
                    if (work[key] == WIN)
                        r = KPKResult::WIN;
                    batched.set(key, r);
                } else {
                    BoardSetup s = from_idx(key);
                    if (!illegal_pos(s.wking, s.bking, s.wpawn)){
                        // if we can not force a win, its a draw.
                        batched.set(key, KPKResult::DRAW);
                        // std::ostringstream oss;
                        // oss << "Undetermined legal position\n" << "WKING: "<<s.wking.to_string() << " BKING: " << s.bking.to_string() << " WPAWN: " << s.wpawn.to_string() << " wtm: " << s.is_white;
                        // throw std::runtime_error(oss.str());
                    }
                }
            }
            res.at((key-1)/8) = batched;

        }
        return res;
    }

    const DataArr& get_arr(){
        static DataArr arr = compute_table();
        return arr;
    }

    void precompute_kpk(){
        (void) get_arr();
    }

    std::optional<Result> probe(const Board& board){
        if (board.get_num_pieces() != 3)
            return std::nullopt;
        BB wpawn_bb = board.get_piece_bb<true>(PieceType::PAWN);
        BB wking_bb = board.get_piece_bb<true>(PieceType::KING);
        BB bking_bb = board.get_piece_bb<false>(PieceType::KING);
        Color stm = board.get_turn_color();
        bool white_perspective=true;
    wpawn_set:
        if ( !wpawn_bb){
            BB bpawn_bb = board.get_piece_bb<false>(PieceType::PAWN);
            if (bpawn_bb){
                wpawn_bb = BitBoard::flip_180(bpawn_bb);
                BB tmp = wking_bb;
                wking_bb = BitBoard::flip_180(bking_bb);
                bking_bb = BitBoard::flip_180(tmp);
                white_perspective = false;
                stm = stm.other();
                goto wpawn_set;
            } else{
                return std::nullopt;
            }
        }
        assert(wking_bb);
        assert(bking_bb);
        Square wpawn = BitBoard::lsbsq(wpawn_bb);
        Square wking = BitBoard::lsbsq(wking_bb);
        Square bking = BitBoard::lsbsq(bking_bb);

        const DataArr& table = get_arr();
        int k = key(wking, bking, wpawn, stm == Color::WHITE);

        KPKResult res = table[k/8].get(k);

        if (res == KPKResult::DRAW)
            return {Result::DRAW};
        if (white_perspective)
            return {Result::WHITE};
        return {Result::BLACK}; 
    }
    std::optional<Result>  KPKTable::probe_res(const Board& board) const{
        return probe(board);
    }
    void KPKTable::init(){
        precompute_kpk();
    }
}