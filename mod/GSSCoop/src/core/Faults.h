#pragma once
#include <cstdint>
#include <string>
#include <string_view>

namespace gsscoop::core
{

// One part's failures: which are worth a log line, and when it has failed too often to keep running.
class FaultCounter
{
  public:
    static constexpr double k_log_interval = 30.0;

    struct Report
    {
        bool log{};              // the first failure, then at most one per k_log_interval
        std::uint32_t repeats{}; // failures that got no line since the last one
        bool gave_up{};          // this failure reached the limit; true once
    };

    // limit: failures in a row before giving up; 0 never gives up
    explicit constexpr FaultCounter(std::uint32_t limit = 0) : m_limit(limit) {}

    Report failed(double now);
    void passed() { m_row = 0; }

    bool gave_up() const { return m_gave_up; }
    std::uint64_t total() const { return m_total; }
    void reset() { *this = FaultCounter(m_limit); }

  private:
    std::uint32_t m_limit;
    std::uint32_t m_row{};
    std::uint32_t m_unlogged{};
    std::uint64_t m_total{};
    double m_next_log{};
    bool m_gave_up{};
};

// "bad index", or "bad index (and 41 more since the last line)"
std::string fault_text(std::string_view error, const FaultCounter::Report& report);

// Inside a catch block: what() of the exception being handled, or "unknown error".
std::string current_error();

} // namespace gsscoop::core
