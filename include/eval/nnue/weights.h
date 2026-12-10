// Copyright 2026 Filip Agert
#pragma once
#include <string_view>
// To hardcode bake in the weights into the executeable
namespace Eval::NNUE {
extern const std::string_view nnue_weights;
extern const std::string_view nnue_net_id;
} // namespace Eval::NNUE
