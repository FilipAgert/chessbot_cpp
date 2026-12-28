#include "tables/kpk.h"
namespace Tables{
    using DataArr = KPKTable::DataArr;

    DataArr compute_kpk_table(){

    }

    const DataArr& KPKTable::get_arr() const{
        static DataArr arr = compute_kpk_table();
        return arr;
    }
}