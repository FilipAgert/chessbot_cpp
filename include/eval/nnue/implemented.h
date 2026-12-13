// Copyright 2026 Filip Agert
#pragma once
#include "eval/nnue/network_io.h"
#include "eval/nnue/nnueval.h"
#include <string_view>

namespace Eval::NNUE {

enum class NNUEImpl { NoBucket16_1, NoBucket512_1 };
NNUEImpl from_str(std::string_view network_id);
NNUEval create_nnueval(NNUEImpl type, NetworkReader &reader);
} // namespace Eval::NNUE
