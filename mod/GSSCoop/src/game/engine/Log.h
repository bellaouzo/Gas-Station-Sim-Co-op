#pragma once
// "[GSSCoop/<subsystem>] message" into UE4SS.log, both consoles and this instance's own log file.
// Callers format with std::format into a UTF-8 std::string; this converts once.
#include <filesystem>
#include <string>
#include <string_view>

namespace gsscoop::game
{

// Byte-wise: Unreal names and paths are ASCII in practice. narrow() turns anything else into '?'.
std::wstring widen(std::string_view s);
std::string narrow(std::wstring_view s);

enum class LogLevel
{
    Verbose,
    Info,
    Warning,
    Error,
};

// Never throws: a line that can't be written is dropped.
void log(LogLevel level, std::string_view subsystem, std::string_view message) noexcept;
void set_verbose(bool enabled);
// Two instances on one PC share UE4SS.log and overwrite each other's lines, so each also writes
// <dir>/gsscoop-<GSSCOOP_ROLE>.log (gsscoop.log without the variable), truncated at start.
void open_log_file(const std::filesystem::path& dir);

inline void log_info(std::string_view sub, std::string_view msg) { log(LogLevel::Info, sub, msg); }
inline void log_warn(std::string_view sub, std::string_view msg) { log(LogLevel::Warning, sub, msg); }
inline void log_error(std::string_view sub, std::string_view msg) { log(LogLevel::Error, sub, msg); }
inline void log_verbose(std::string_view sub, std::string_view msg) { log(LogLevel::Verbose, sub, msg); }

} // namespace gsscoop::game
