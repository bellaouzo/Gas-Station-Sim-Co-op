#pragma once
// Dennis, the graffiti artist (docs/systems/events.md, "Implemented: Dennis on clients"). The host announces
// his pawn; a client shows a replica with no AI and sends its player's hits on it to the host.
#include "core/protocol/ActionMessages.h"
#include "core/protocol/EventMessages.h"
#include "core/Types.h"
#include "PawnRoster.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace gsscoop::core
{

// entity: Dennis's DennisSpawn id; args are the f32 damage, as for HitCustomer (encode_hit)
inline constexpr ActionId k_action_hit_dennis = 162;

using DennisRoster = PawnRoster<DennisSpawnMsg>;

inline constexpr double k_dennis_laugh_wait = 2.5; // seconds
inline constexpr double k_dennis_sound_hold = 3.0; // seconds
inline constexpr std::size_t k_dennis_sounds_held = 4;

// Host: Customer_Denis_C laughs in BeginPlay, before the scan has given him an id, so the laugh is kept
// for the next Dennis the scan finds.
class DennisArrival
{
  public:
    void laughed(std::string sound, double now);
    std::optional<std::string> take(double now);

  private:
    std::string m_sound;
    double m_at{};
};

// Client: lines for a Dennis whose replica isn't spawned yet, played once it is.
class DennisLines
{
  public:
    void hold(const DennisSoundMsg& msg, double now);
    std::vector<DennisSoundMsg> take(NetId id, double now);
    void drop(NetId id);
    void clear() { m_held.clear(); }
    std::size_t size() const { return m_held.size(); }

  private:
    struct Held
    {
        DennisSoundMsg msg;
        double at{};
    };
    std::vector<Held> m_held;
};

// EPathFollowingStatus, which Dennis_Animbp_C copies from his AI controller into AiMovementState.
inline constexpr std::uint8_t k_path_idle = 0;
inline constexpr std::uint8_t k_path_moving = 3;

inline constexpr float k_dennis_walk_speed = 20.f; // cm/s
inline constexpr double k_dennis_stop_delay = 0.3; // seconds

// Client: a replica has no AI controller, so its walk state comes from its speed. A short dip keeps the
// walk going, so a late pose doesn't flick him to idle for a frame.
class DennisGait
{
  public:
    std::uint8_t update(float speed, double now);
    void reset() { m_last_fast = -1.0; }

  private:
    double m_last_fast{-1.0};
};

inline constexpr float k_dennis_bomb_range = 400.f; // cm, as Customer_Denis_C:TryThrowBomb
inline constexpr double k_dennis_bomb_check = 0.1;  // seconds

// Host: what Customer_Denis_C:TryThrowBomb reads before he throws at player 0.
struct DennisBombState
{
    Vec3 pos;
    float speed{}; // cm/s
    bool cooldown{};
    bool hit_react{};
};

struct DennisBombPlayer
{
    PlayerId id{k_no_player};
    Vec3 pos;
};

// The nearest player within range, with TryThrowBomb's rules: he stands still and isn't cooling down or
// reacting to a hit. nullopt for none.
std::optional<PlayerId> dennis_bomb_target(const DennisBombState& dennis, const std::vector<DennisBombPlayer>& players);

} // namespace gsscoop::core
