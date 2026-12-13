#include "Faults.h"

#include <exception>
#include <format>

namespace gsscoop::core
{

FaultCounter::Report FaultCounter::failed(double now)
{
    Report report;
    ++m_row;
    if (m_limit > 0 && m_row >= m_limit && !m_gave_up)
    {
        m_gave_up = true;
        report.gave_up = true;
    }
    report.log = m_total == 0 || now >= m_next_log || report.gave_up;
    ++m_total;
    if (report.log)
    {
        report.repeats = m_unlogged;
        m_unlogged = 0;
        m_next_log = now + k_log_interval;
    }
    else
    {
        ++m_unlogged;
    }
    return report;
}

std::string fault_text(std::string_view error, const FaultCounter::Report& report)
{
    if (report.repeats == 0)
    {
        return std::string(error);
    }
    return std::format("{} (and {} more since the last line)", error, report.repeats);
}

std::string current_error()
{
    try
    {
        throw;
    }
    catch (const std::exception& e)
    {
        return e.what();
    }
    catch (...)
    {
        return "unknown error";
    }
}

} // namespace gsscoop::core
