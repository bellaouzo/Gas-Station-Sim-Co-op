#pragma once
// Client fetching the host's save: when to stop waiting for the host.
#include <cstdint>
#include <optional>
#include <string_view>

namespace gsscoop::core
{

class FetchTimers
{
  public:
    static constexpr double k_answer_grace = 10.0;  // added to the connect timeout: the host reads its save first
    static constexpr double k_stall_timeout = 20.0; // no new bytes for this long
    // The host repeats its wait notice every 5 s, so this much silence means it is gone.
    static constexpr double k_wait_timeout = 15.0;
    // A host's intro takes about 66 s from its map load; a wait longer than this is not an intro.
    static constexpr double k_max_host_wait = 240.0;

    enum class GiveUp : std::uint8_t
    {
        No,
        NoAnswer,
        Stalled,
        HostSilent, // the wait notices stopped
        IntroTooLong,
    };

    void start(double now, double connect_timeout);
    // the host's notice that it is in its intro
    void on_intro_wait(std::uint16_t seconds, double now);
    // every tick, with the session's world_received and world_size
    GiveUp tick(double now, std::uint32_t received, std::uint32_t size);

    bool waiting() const { return m_wait_since.has_value(); }
    // the last notice's estimate of when the save comes
    int wait_seconds_left(double now) const;

  private:
    double m_deadline{};
    std::uint32_t m_received{};
    std::optional<double> m_wait_since;
    double m_wait_until{};
};

std::string_view give_up_text(FetchTimers::GiveUp why);

} // namespace gsscoop::core
