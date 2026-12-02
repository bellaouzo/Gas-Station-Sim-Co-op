#include "Log.h"

#include <DynamicOutput/DynamicOutput.hpp>

#include <atomic>
#include <string>

namespace gsscoop::game
{
namespace
{

std::atomic<bool> g_verbose{false};

} // namespace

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

void log(LogLevel level, std::string_view subsystem, std::string_view message)
{
    using RC::LogLevel::Default;
    using RC::LogLevel::Error;
    using RC::LogLevel::Verbose;
    using RC::LogLevel::Warning;

    if (level == LogLevel::Verbose && !g_verbose)
    {
        return;
    }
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

} // namespace gsscoop::game
