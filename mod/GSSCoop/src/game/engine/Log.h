#pragma once
// "[GSSCoop/<subsystem>] message" into UE4SS.log, both consoles and this instance's own log file.
// Callers format with std::format into a UTF-8 std::string; this converts once.
#include "core/LogCategories.h"

#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <utility>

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
// Verbose lines are kept for the categories in mask; a line's category comes from its subsystem.
void set_log_mask(core::LogMask mask);
bool log_on(core::LogCat cat) noexcept;
// Two instances on one PC share UE4SS.log, and it starts over on every launch, so each instance also
// writes its own <dir>/gsscoop-<GSSCOOP_ROLE or pid>-<start time>.log. The newest 20 are kept.
void open_log_file(const std::filesystem::path& dir);
// The file is written through at once for a warning or an error, and otherwise at most twice a second,
// when a line is written or this runs. Call it once a frame so the last lines don't wait for the next one.
void flush_log_if_due() noexcept;
void flush_log() noexcept;

inline void log_info(std::string_view sub, std::string_view msg)
{
    log(LogLevel::Info, sub, msg);
}
inline void log_warn(std::string_view sub, std::string_view msg)
{
    log(LogLevel::Warning, sub, msg);
}
inline void log_error(std::string_view sub, std::string_view msg)
{
    log(LogLevel::Error, sub, msg);
}
inline void log_verbose(std::string_view sub, std::string_view msg)
{
    log(LogLevel::Verbose, sub, msg);
}

// A verbose line for one category. The text is only formatted when that category is logged.
template <class... Args>
void trace(core::LogCat cat, std::string_view sub, std::format_string<Args...> fmt, Args&&... args)
{
    if (log_on(cat))
    {
        log(LogLevel::Verbose, sub, std::format(fmt, std::forward<Args>(args)...));
    }
}

} // namespace gsscoop::game
