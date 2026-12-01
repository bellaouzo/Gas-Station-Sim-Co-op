#include "TracerLog.h"

#include <DynamicOutput/DynamicOutput.hpp>

#include <string>

namespace gsstracer
{
namespace
{

std::wstring line(std::string_view message)
{
    return L"[GSSTracer] " + std::wstring(message.begin(), message.end()) + L"\n";
}

} // namespace

// Text goes in as an argument, never as the format string (paths may contain braces).
void log_info(std::string_view message)
{
    RC::Output::send<RC::LogLevel::Default>(STR("{}"), line(message));
}

void log_error(std::string_view message)
{
    RC::Output::send<RC::LogLevel::Error>(STR("{}"), line(message));
}

} // namespace gsstracer
