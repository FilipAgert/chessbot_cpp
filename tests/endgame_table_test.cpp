#include <gtest/gtest.h>
#include "tables/kpk.h"


TEST(KPK_TABLE, generation){
    ASSERT_NO_THROW(Tables::precompute());
}