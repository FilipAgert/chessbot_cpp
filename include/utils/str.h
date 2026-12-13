#pragma once
#include <charconv>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
namespace Utils {

std::vector<std::string> split(const std::string_view full, char del);
/**
 * @brief Trim whitespaces from a string
 *
 * @param[[TODO:direction]] full [TODO:description]
 */
std::string_view trim(std::string_view full);
/**
 * @brief Join strings in vector into full string with deliminiter.
 *
 * @param strings
 * @param del
 * @return std::string
 */
std::string join(const std::vector<std::string> &strings, char del);

std::optional<int> try_process_int(std::string_view intstring);

std::optional<double> try_process_double(std::string_view doublestring);

std::optional<float> try_process_float(std::string_view floatstring);

std::optional<long> try_process_long(std::string_view longstring);
} // namespace Utils