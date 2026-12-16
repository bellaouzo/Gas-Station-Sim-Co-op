#include "Log.h"

#include "common/Platform.h"
#include "core/Version.h"
#include "platform/LogFiles.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <DynamicOutput/DynamicOutput.hpp>
#include <fstream>
#include <mutex>
#include <process.h>
#include <string>

namespace gsscoop::game
{
namespace
{

constexpr std::size_t k_logs_kept = 20; // both instances of about ten test runs

std::atomic<core::LogMask> g_log_mask{core::k_log_none};
std::mutex g_file_mutex;
std::ofstream g_file;
// Both under g_file_mutex.
bool g_unflushed = false;
std::chrono::steady_clock::time_point g_flushed_at;

constexpr auto k_flush_every = std::chrono::milliseconds(500);

void flush_locked()
{
    g_file.flush();
    g_unflushed = false;
    g_flushed_at = std::chrono::steady_clock::now();
}

void flush_if_due_locked()
{
    if (g_unflushed && std::chrono::steady_clock::now() - g_flushed_at >= k_flush_every)
    {
        flush_locked();
    }
}

const char* level_tag(LogLevel level)
{
    switch (level)
    {
    case LogLevel::Verbose:
        return "verbose ";
    case LogLevel::Warning:
        return "warning ";
    case LogLevel::Error:
        return "error ";
    case LogLevel::Info:
        break;
    }
    return "";
}

// HH:MM:SS.mmm in local time. localtime_s, not current_zone(): that one reads the time zone database
// and can throw.
std::string clock_text()
{
    const auto now = std::chrono::system_clock::now();
    const std::time_t secs = std::chrono::system_clock::to_time_t(now);
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000;
    std::tm local{};
    if (localtime_s(&local, &secs) != 0)
    {
        return "--:--:--.---";
    }
    char buf[16];
    std::snprintf(buf, sizeof buf, "%02d:%02d:%02d.%03d", local.tm_hour, local.tm_min, local.tm_sec,
                  static_cast<int>(ms));
    return buf;
}

void write_file(LogLevel level, std::string_view subsystem, std::string_view message)
{
    std::lock_guard lock(g_file_mutex);
    if (!g_file.is_open())
    {
        return;
    }
    g_file << clock_text() << ' ' << level_tag(level) << '[' << subsystem << "] " << message << '\n';
    g_unflushed = true;
    if (level == LogLevel::Warning || level == LogLevel::Error)
    {
        flush_locked();
    }
    else
    {
        flush_if_due_locked();
    }
}

} // namespace

void open_log_file(const std::filesystem::path& dir)
{
    const std::string role = platform::clean_role(platform::env_var("GSSCOOP_ROLE"));
    const auto pid = static_cast<std::uint32_t>(_getpid());
    const std::time_t secs = std::time(nullptr);
    std::tm started{};
    localtime_s(&started, &secs);
    const auto path = dir / platform::log_file_name(role, pid, started);
    {
        std::lock_guard lock(g_file_mutex);
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        g_file.open(path, std::ios::out | std::ios::trunc);
        if (!g_file.is_open())
        {
            return;
        }
        char date[32];
        std::strftime(date, sizeof date, "%Y-%m-%d %H:%M:%S", &started);
        g_file << "GSSCoop " << core::k_mod_version << ", protocol " << core::k_protocol_version << ", role "
               << (role.empty() ? "none" : role) << ", pid " << pid << ", started " << date
               << "; the game build follows once Steam is up\n";
        flush_locked();
    }
    platform::prune_logs(dir, k_logs_kept);
    log_info("log", "this instance logs to " + path.string());
}

void flush_log_if_due() noexcept
{
    try
    {
        std::lock_guard lock(g_file_mutex);
        flush_if_due_locked();
    }
    catch (...)
    {
    }
}

void flush_log() noexcept
{
    try
    {
        std::lock_guard lock(g_file_mutex);
        if (g_unflushed)
        {
            flush_locked();
        }
    }
    catch (...)
    {
    }
}

std::wstring widen(std::string_view s)
{
    // Log text is ASCII/UTF-8; a byte-wise widen is enough for ASCII and harmless otherwise.
    return std::wstring(s.begin(), s.end());
}

std::string narrow(std::wstring_view s)
{
    std::string out;
    out.reserve(s.size());
    for (const auto ch : s)
    {
        out.push_back(ch < 128 ? static_cast<char>(ch) : '?');
    }
    return out;
}

void set_log_mask(core::LogMask mask)
{
    g_log_mask = mask;
}

bool log_on(core::LogCat cat) noexcept
{
    return (g_log_mask.load(std::memory_order_relaxed) & core::log_bit(cat)) != 0;
}

void log(LogLevel level, std::string_view subsystem, std::string_view message) noexcept
{
    using RC::LogLevel::Default;
    using RC::LogLevel::Error;
    using RC::LogLevel::Verbose;
    using RC::LogLevel::Warning;

    if (level == LogLevel::Verbose &&
        (g_log_mask.load(std::memory_order_relaxed) == core::k_log_none || !log_on(core::log_cat_of(subsystem))))
    {
        return;
    }
    // Callers log from catch blocks and hook callbacks, so a failure to log is dropped here.
    try
    {
        write_file(level, subsystem, message);
        // Pass the text as an argument, never as the format string: messages may contain '{' / '}'.
        const std::wstring line = L"[GSSCoop/" + widen(subsystem) + L"] " + widen(message) + L"\n";
        switch (level)
        {
        case LogLevel::Verbose:
            RC::Output::send<Verbose>(STR("{}"), line);
            break;
        case LogLevel::Info:
            RC::Output::send<Default>(STR("{}"), line);
            break;
        case LogLevel::Warning:
            RC::Output::send<Warning>(STR("{}"), line);
            break;
        case LogLevel::Error:
            RC::Output::send<Error>(STR("{}"), line);
            break;
        }
    }
    catch (...)
    {
    }
}

} // namespace gsscoop::game
