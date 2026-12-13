#pragma once
// The tutorial's story moments in co-op (docs/systems/quests.md, "Implemented: story moments"): phone calls
// and the prologue's biker scene play for every player, and the phone booth rings with the host's.
#include "core/protocol/StoryMessages.h"

#include <cstdint>
#include <map>
#include <optional>
#include <utility>

namespace gsscoop::core
{

inline constexpr double k_cue_repeat_window = 30.0;

// Story moments shown on this machine, its own player's or another's, so a moment two players start at the
// same time is shown once.
class CueLog
{
  public:
    // True the first time within k_cue_repeat_window; false for a repeat.
    bool first(StoryCueKind kind, std::uint8_t arg, double now);
    void reset() { m_seen.clear(); }

  private:
    std::map<std::pair<StoryCueKind, std::uint8_t>, double> m_seen;
};

inline constexpr double k_ring_quiet = 2.0; // seconds of silence before a ringing booth counts as stopped

// The booth's ring as polls read it. A ring starts at once and stops only after k_ring_quiet of silence,
// so a ring sound with gaps reads as one ring.
class RingDebounce
{
  public:
    bool observe(bool playing, double now);
    bool ringing() const { return m_ringing; }
    void reset();

  private:
    bool m_ringing{};
    double m_heard{};
};

enum class RingAction
{
    None,
    Start,
    Stop,
};

inline constexpr double k_ring_grace = 1.5;  // the local game's own objective gets this long to follow
inline constexpr double k_ring_retry = 10.0; // one correction per difference, again after this

// Client: makes its booth ring when the host's does and stop when it stops.
class RingFollow
{
  public:
    RingAction decide(bool host, bool local, double now);
    void reset();

  private:
    std::optional<double> m_differs_since;
    std::optional<double> m_acted_at;
};

inline constexpr double k_scene_max_wait = 120.0;   // a busy player gets the scene this long after it started
inline constexpr double k_scene_unlock_after = 6.0; // after the scene ended, a player still held is let go
inline constexpr double k_scene_max_length = 300.0; // or this long after it started without an end

enum class SceneStep
{
    Wait,
    Play,
    GiveUp,
};

// One story scene on this machine: started by its own player, or by another and played here once this
// player is free. Also says when to check that the scene let the player go.
class ScenePlan
{
  public:
    void started_here(double now);
    // Another player started it. False if this machine has it already.
    bool requested(double now);
    // While requested: play once the player is free, or give up after k_scene_max_wait.
    SceneStep step(bool player_free, double now);
    void ended(double now);
    // Once: k_scene_unlock_after past the end, or k_scene_max_length past the start without one.
    bool unlock_due(double now);

    bool pending() const { return m_requested_at.has_value(); }
    bool played() const { return m_started_at.has_value(); }
    bool ended() const { return m_ended_at.has_value(); }
    bool given_up() const { return m_given_up; }
    void reset();

  private:
    std::optional<double> m_requested_at;
    std::optional<double> m_started_at;
    std::optional<double> m_ended_at;
    bool m_given_up{};
    bool m_unlock_checked{};
};

inline constexpr float k_scene_side_step = 150.f;

// Where player local gets a scene that player starter started at origin, facing yaw (degrees): beside the
// starter, to the right or the left and a step farther out for each further player, so nobody stands inside
// another player's puppet.
Vec3 scene_spot(const Vec3& origin, float yaw, PlayerId starter, PlayerId local);

// Client: the host's VIP got its objective marker on this objective already.
class VipMarkLog
{
  public:
    // True when the marker is due: a new objective or a new VIP.
    bool due(std::uint64_t objective, NetId vip) const;
    void marked(std::uint64_t objective, NetId vip);
    void reset() { m_marked.reset(); }

  private:
    std::optional<std::pair<std::uint64_t, NetId>> m_marked;
};

} // namespace gsscoop::core
