#pragma once
// Car wash pistols in players' hands (docs/systems/maintenance.md, "the pistol in another player's hands").
#include "core/sync/ItemMotion.h"
#include "core/Types.h"

#include <cstdint>
#include <map>

namespace gsscoop::core
{

struct PistolLook
{
    bool firing{};
    std::uint8_t nozzle{};

    bool operator==(const PistolLook&) const = default;
};

// What showing a new look of another player's pistol takes, in this order: the nozzle, then the spray.
struct PistolChange
{
    bool nozzle{};
    bool start{};
    bool stop{};

    bool any() const { return nozzle || start || stop; }
};

// Another player's pistols as this machine shows them.
class PistolLooks
{
  public:
    PistolChange apply(NetId station, const PistolLook& want);
    // The pistol went back to its station: true if it was spraying here.
    bool forget(NetId station);
    bool firing(NetId station) const;
    void clear();

  private:
    std::map<NetId, PistolLook> m_shown;
};

enum class PistolSend
{
    None,
    Pose,   // moved, or the keepalive: unreliable
    Change, // picked up, or the spray or nozzle changed: reliable, at once
};

// The pistols this machine's player holds.
class PistolStream
{
  public:
    PistolSend read(NetId station, const PistolLook& look, const Vec3& pos, const Rot3& rot, double now,
                    double interval);
    // Not held any more: true if it was, so the put down goes out.
    bool drop(NetId station);
    bool holds(NetId station) const { return m_mine.contains(station); }
    void clear() { m_mine.clear(); }

  private:
    struct Mine
    {
        PoseGate gate;
        PistolLook look;
    };

    std::map<NetId, Mine> m_mine;
};

} // namespace gsscoop::core
