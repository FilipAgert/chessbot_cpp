#include <gtest/gtest.h>
#include "tables/kpk.h"

void fen_test(std::string fen, std::string res){
    Board board(fen);
    std::optional<Tables::Result> probed = Tables::probe(board);
    if (!res.empty())
        ASSERT_TRUE(probed.has_value());
    else
        ASSERT_FALSE(probed.has_value());
    if (probed){
        Tables::Result r = *probed;
        
        if (res == "w")
            ASSERT_EQ(r,Tables::Result::WHITE);
        else if (res == "b")
            ASSERT_EQ(r,Tables::Result::BLACK);
        else if (res == "d")
            ASSERT_EQ(r,Tables::Result::DRAW);
        else
            ASSERT_FALSE(true) << "Wrong input";
    }

}
TEST(KPK_TABLE, generation){
    ASSERT_NO_THROW(Tables::precompute());
}

TEST(KPK_TABLE, WHITE_WINS){
    fen_test("8/8/8/8/8/8/P1k5/K7 w - - 0 1", "w");
    fen_test("8/8/3P4/8/8/8/2k5/K7 w - - 0 1", "w");
}
TEST(KPK_TABLE, DRAWS){
    fen_test("8/8/8/8/8/8/P1k5/K7 b - - 0 1", "d");
}
TEST(KPK_TABLE,BLACK_WINS){
    fen_test("8/8/8/8/8/8/2kp4/K7 b - - 0 1", "b");
}