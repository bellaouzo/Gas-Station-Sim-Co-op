#include "Log.h"

#include <DynamicOutput/DynamicOutput.hpp>

#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <mutex>
#include <string>

namespace gsscoop::game
{
namespace
{

std::atomic<bool> g_verbose{false};
std::mutex g_file_mutex;
std::ofstream g_file;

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
    g_file.flush();
}

std::string role_suffix()
{
    char* value = nullptr;
    std::size_t size = 0;
    std::string role;
    if (_dupenv_s(&value, &size, "GSSCOOP_ROLE") == 0 && value)
    {
        for (const char* c = value; *c; ++c)
        {
            if (std::isalnum(static_cast<unsigned char>(*c)))
            {
                role.push_back(*c);
            }
        }
        std::free(value);
    }
    return role.empty() ? std::string{} : "-" + role;
}

} // namespace

void open_log_file(const std::filesystem::path& dir)
{
    std::lock_guard lock(g_file_mutex);
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    g_file.open(dir / ("gsscoop" + role_suffix() + ".log"), std::ios::out | std::ios::trunc);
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

void set_verbose(bool enabled) { g_verbose = enabled; }

void log(LogLevel level, std::string_view subsystem, std::string_view message) noexcept
{
    using RC::LogLevel::Default;
    using RC::LogLevel::Error;
    using RC::LogLevel::Verbose;
    using RC::LogLevel::Warning;

    if (level == LogLevel::Verbose && !g_verbose)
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
