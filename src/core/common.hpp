#pragma once

#include <windows.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace onz {

#ifndef ONZ_VERSION
#define ONZ_VERSION "0.0.0"
#endif

inline constexpr const char* kVersion = ONZ_VERSION;

// printf-style helper returning std::string.
std::string fmt(const char* format, ...);

std::wstring widen(std::string_view s);
std::string narrow(std::wstring_view s);
std::string trim(std::string s);
std::string lower(std::string s);
std::string hex(uint64_t value, int width = 0);
std::string json_escape(std::string_view s);

std::filesystem::path exe_path();
std::filesystem::path exe_dir();

// Relogio monotonico de alta resolucao (QueryPerformanceCounter) em ms.
// Evita a quantizacao de ~15.6 ms do GetTickCount64 no loop de mira.
double monotonic_ms() noexcept;

// Logging: one line to stdout (and stderr for errors), flushed.
void log_line(std::string_view line);
void log_info(std::string_view line);
void log_warn(std::string_view line);
void log_error(std::string_view line);

}  // namespace onz
