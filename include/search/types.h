/**
 * @file types.h
 * @author Filip Agert (filip.agert@gmail.com)
 * @brief Types used in the search
 * @version 0.1
 * @date 2026-12-19
 *
 * @copyright Copyright (c) 2026
 *
 */
#pragma once
#include <cstdint>
enum class Bound : uint8_t { Invalid = 0, LB = 1, UB = 2, Exact = 3, Timeout = 4 };