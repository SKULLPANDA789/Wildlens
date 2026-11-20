#pragma once
#include <cstdio>
#include <string>

namespace wl {
void logInit(const std::string& path);
void logWrite(const char* level, const char* text);
}  // namespace wl

#define logInfo(...)  do { char _b[4096]; std::snprintf(_b, sizeof _b, __VA_ARGS__); ::wl::logWrite("info", _b); } while (0)
#define logError(...) do { char _b[12288]; std::snprintf(_b, sizeof _b, __VA_ARGS__); ::wl::logWrite("ERROR", _b); } while (0)
