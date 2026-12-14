#pragma once
// Elvis, the Halloween ghost (docs/systems/events.md, "Implemented: Elvis on clients"). Every game's
// Event_Elvis_C would send its own at 22:00 on its own random route, so a client skips its event and shows
// a replica of the host's instead.
#include "core/protocol/EventMessages.h"
#include "core/Types.h"
#include "PawnRoster.h"

#include <cstddef>
#include <map>
#include <vector>

namespace gsscoop::core
{

using ElvisRoster = PawnRoster<ElvisSpawnMsg>;

inline constexpr double k_elvis_fade_wait = 3.0; // seconds; his fade takes one

// Client: replicas fading out after the host's Elvis left. Each removes itself when its fade ends; one
// still here k_elvis_fade_wait later is due to be destroyed.
class ElvisFades
{
  public:
    void start(NetId id, double now);
    // The fades that ran out of time, forgotten here.
    std::vector<NetId> overdue(double now);
    void done(NetId id) { m_started.erase(id); }
    bool fading(NetId id) const { return m_started.contains(id); }
    std::size_t size() const { return m_started.size(); }
    void clear() { m_started.clear(); }

  private:
    std::map<NetId, double> m_started;
};

// Client: whether ElvisNew_C:MakeElvisAppear is skipped. A replica walks its own shuffled route too, and
// at its end it would fade out while the host's Elvis still walks, so only the host's leaving fades it.
bool skip_elvis_appear(bool showing_host, bool replica, bool appear, bool host_fade);

} // namespace gsscoop::core
