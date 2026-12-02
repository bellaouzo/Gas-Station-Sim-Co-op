#pragma once
#include <cstdint>
#include <optional>

namespace gsscoop::core
{

struct GameClock
{
    std::int64_t days{};
    int hours{};
    int minutes{};
};

std::int64_t total_minutes(const GameClock& c);

class ClockSync
{
  public:
    // Both clocks run at one game minute per real second, so small drift fixes nothing and a snap could
    // repeat or skip an hour tick on the client.
    static constexpr std::int64_t k_snap_minutes = 2;
    static constexpr double k_fight_window = 10.0;

    // host: true once per new game minute
    bool minute_changed(const GameClock& c);

    // client
    static bool needs_snap(const GameClock& local, const GameClock& host);
    // True the first time a snap follows another within the window: something keeps writing the clock back.
    bool snapped(double now);

    void reset();

  private:
    std::optional<std::int64_t> m_last_minute;
    std::optional<double> m_last_snap;
    bool m_fight_reported{};
};

} // namespace gsscoop::core
