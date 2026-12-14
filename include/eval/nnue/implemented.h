// Copyright 2026 Filip Agert
#pragma once
#include "eval/nnue/network_io.h"
#include "eval/nnue/nnueval.h"
#include <filesystem>
#include <string_view>

namespace Eval::NNUE {
extern const std::string_view base_nnuefile;
enum class NNUEImpl { NoBucket16_1, NoBucket512_1, NoBucket32_1 };
NNUEImpl from_str(std::string_view network_id);
NNUEval create_nnueval(NNUEImpl type, NetworkReader &reader);
std::unique_ptr<NNUEval> get_embedded_nnue();
std::unique_ptr<NNUEval> load_nnue_from_file(const std::filesystem::path &path);
} // namespace Eval::NNUE
