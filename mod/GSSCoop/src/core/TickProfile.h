#pragma once
// How long each part of the mod's work in a frame takes, for the state dump and the slow frame line.
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace gsscoop::core
{

class TickProfile
{
  public:
    using Part = std::size_t;

    static constexpr double k_slow_frame = 0.004;
    static constexpr double k_report_interval = 30.0;

    Part add_part(std::string name);
    void add(Part part, double seconds);
    // What inside the part took the time this frame, shown when the part is the slow frame's worst.
    void note(Part part, std::string detail);
    // Ends the frame. When frames were slow, a line about them, at most once per k_report_interval.
    std::optional<std::string> end_frame(double now);
    // The totals, then the parts that took the most time.
    std::vector<std::string> lines(std::size_t most = 15) const;
    void reset();

  private:
    struct Row
    {
        std::string name;
        double total{};
        double worst{};
        double frame{};
        std::string detail;
    };

    std::vector<Row> m_rows;
    std::uint64_t m_frames{};
    std::uint64_t m_slow{};
    double m_total{};
    double m_worst{};
    std::uint64_t m_slow_unreported{};
    double m_worst_unreported{};
    std::string m_worst_part;
    double m_worst_part_time{};
    double m_next_report{};
};

} // namespace gsscoop::core
