// Copyright 2026 Filip Agert
#include "eval/nnue/implemented.h"
#include "eval/nnue/architectures.h"

namespace Eval::NNUE {
NNUEImpl from_str(std::string_view network_id) {
    if (network_id == "0b_16_1")
        return NNUEImpl::NoBucket16_1;
    else if (network_id == "0b_512_1")
        return NNUEImpl::NoBucket512_1;
    else
        throw std::invalid_argument("Unknown network type! Not implemented.");
}
NNUEval create_nnueval(NNUEImpl type, NetworkReader &reader) {
    switch (type) {
    case NNUEImpl::NoBucket16_1:
        return NNUEval::template create<Network_0B_16_1::Net>(reader);
    case NNUEImpl::NoBucket512_1:
        return NNUEval::template create<Network_0B_512_1::Net>(reader);

    default:
        throw std::invalid_argument("Unknown network type!");
    }
}

} // namespace Eval::NNUE
