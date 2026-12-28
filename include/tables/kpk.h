#pragma once
#include "tables/egtb.h"
#include "core/coordinate.h"

namespace Tables{


    
    class KPKTable : public EGTable {
        private: 
        inline int pawn_key(Square wpawn) {
            assert(wpawn.square > 7);
            assert(wpawn.square <= Square::A7);
            return static_cast<int>(wpawn.square) - 8;
        }
        inline int key(Square wking, Square bking, Square wpawn){
            return wking.square * 64 * 64 + bking.square * 64 + pawn_key(wpawn);
        }

    };

}