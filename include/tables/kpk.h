#pragma once
#include "tables/egtb.h"
#include "core/coordinate.h"
#include <array>
namespace Tables{

    
    
    class KPKTable : public EGTable {
        private: 
        static constexpr size_t PAWN_UNIQUE = (64-16)/2;
        static constexpr size_t NUM_ENTRIES = 64*64*2*PAWN_UNIQUE;
        enum class KPKResult: uint8_t{WIN, DRAW};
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
        };
        static constexpr size_t BATCHED_NUM_ENTRIES = NUM_ENTRIES / 8;
        public:
        using DataArr = std::array<BatchedResult, BATCHED_NUM_ENTRIES>;
        private:
        const DataArr &get_arr() const;
        
        /**
         * @brief Pawn key using symmetry left/right.
         * 
         * @param wpawn 
         * @return int 
         */
        inline int pawn_key(Square wpawn) {
            assert(wpawn.square > 7);
            assert(wpawn.square <= Square::A7);
            Rank r= wpawn.rank();
            File f = wpawn.file();
            return (r.rank-1) * 4 + std::min(static_cast<int>(f.file), 7-f.file);
        }
        inline int key(Square wking, Square bking, Square wpawn, bool white_to_move){
            return wking.square * 64 * PAWN_UNIQUE * 2+ bking.square * PAWN_UNIQUE*2 + static_cast<int>(white_to_move) * PAWN_UNIQUE + pawn_key(wpawn);
        }

        inline KPKResult get(int key){
            assert(key < NUM_ENTRIES);
            const BatchedResult batched = get_arr()[key/8];
            return batched.get(key);
        }
    };

}