#pragma once
// What the session sent and got per second over a report window, by message type, for the [perf] log.
#include "NetStats.h"

#include <cstddef>
#include <optional>
#include <string>

namespace gsscoop::core
{

class NetWindow
{
  public:
    static constexpr double k_report_interval = 30.0;

    // The window's line once it is due, then a new window starts. most: how many message types it names.
    std::optional<std::string> report(const NetStats& stats, double now, std::size_t most = 5);
    void reset() { m_started = -1.0; }

  private:
    NetStats m_start;
    double m_started{-1.0};
};

} // namespace gsscoop::core
