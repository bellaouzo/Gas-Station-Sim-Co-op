#pragma once
// "[GSSCoop/<subsystem>] message" into UE4SS.log and both consoles.
// Callers format with std::format into a UTF-8 std::string; this converts once.
#include <string_view>

namespace gsscoop::game
{

enum class LogLevel
{
    Verbose,
    Info,
    Warning,
    Error,
};

void log(LogLevel level, std::string_view subsystem, std::string_view message);
void set_verbose(bool enabled);

inline void log_info(std::string_view sub, std::string_view msg) { log(LogLevel::Info, sub, msg); }
inline void log_warn(std::string_view sub, std::string_view msg) { log(LogLevel::Warning, sub, msg); }
inline void log_error(std::string_view sub, std::string_view msg) { log(LogLevel::Error, sub, msg); }
inline void log_verbose(std::string_view sub, std::string_view msg) { log(LogLevel::Verbose, sub, msg); }

} // namespace gsscoop::game
