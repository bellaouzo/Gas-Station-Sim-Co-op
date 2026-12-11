#pragma once
// Dennis, the graffiti artist (docs/systems/events.md, "Implemented: Dennis on clients"). The host announces
// his pawn; a client shows a replica with no AI and sends its player's hits on it to the host.
#include "core/protocol/ActionMessages.h"
#include "core/protocol/EventMessages.h"
#include "EntityTable.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <unordered_map>
#include <vector>

namespace gsscoop::core
{

// entity: Dennis's DennisSpawn id; args are the f32 damage, as for HitCustomer (encode_hit)
inline constexpr ActionId k_action_hit_dennis = 162;

class DennisRoster
{
  public:
    // Host. Returns the message to broadcast, or nullopt for a pawn already known.
    std::optional<DennisSpawnMsg> add(EntityHandle pawn, DennisSpawnMsg spawn, const std::function<NetId()>& allocate);
    // Host: returns the pawn's id, or k_no_entity if it wasn't tracked.
    NetId remove(EntityHandle handle);
    NetId id_of(EntityHandle handle) const;
    std::vector<EntityHandle> handles() const;

    // Client. False for one already known, or one never announced.
    bool on_spawn(const DennisSpawnMsg& spawn);
    bool on_gone(NetId id);

    const DennisSpawnMsg* find(NetId id) const;
    const std::map<NetId, DennisSpawnMsg>& all() const { return m_pawns; }
    std::size_t size() const { return m_pawns.size(); }
    void clear();

  private:
    std::map<NetId, DennisSpawnMsg> m_pawns;
    std::unordered_map<EntityHandle, NetId> m_by_handle; // host only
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

} // namespace gsscoop::core
