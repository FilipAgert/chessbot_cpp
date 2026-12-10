// Copyright 2026 Filip Agert
#include "eval/nnue/implemented.h"
#include "eval/nnue/architectures.h"

namespace Eval::NNUE {
NNUEval create_nnueval(NNUEImpl type, NetworkReader &reader) {
    switch (type) {
    case NNUEImpl::NoBucket16_1: {
        return NNUEval::template create<Network_0B_16_1::Net>(reader);
    }

    default:
        throw std::runtime_error("Unknown network type!");
    }
}

} // namespace Eval::NNUE
