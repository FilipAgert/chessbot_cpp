// Copyright 2025 Filip Agert
#ifndef CONFIG_H
#define CONFIG_H

#include <string>

#define STR_HELPER(x) #x
#define STR(x) STR_HELPER(x)

#ifndef BOT_BASE_NAME
#define BOT_BASE_NAME chiral_ebt
#endif

#ifndef BUILD_DATE
#define BUILD_DATE dev
#endif
#ifdef BOT_DESC
inline std::string const ID_name = std::string(STR(BUILD_DATE)) + "_" + STR(BOT_BASE_NAME) + "_" + STR(BOT_DESC);
#else
inline std::string const ID_name = std::string(STR(BUILD_DATE)) + "_" + STR(BOT_BASE_NAME);
#endif
inline std::string const ID_author = "filipa";
inline std::string const ID_version = "1.02";

struct ConfigSettings {
    bool aspiration_enable = false;
    bool should_ponder = false;
    std::string parameter_file = "input/parameters.json";
};

constexpr int STANDARD_TIME = 60 * 1000; // 60 seconds. 60 * 5 * 1000;  // 5 minutes
constexpr int STANDARD_TINC = 0;         // 0 seconds additional per move.
constexpr int STANDARD_TIME_BUFFER = 10; // 50 ms buffer to aim for.
constexpr int STANDARD_TIME_FRAC = 25;   // use 1/40th of remanining itme

constexpr int TT_SIZE_MB = 128;

#endif
