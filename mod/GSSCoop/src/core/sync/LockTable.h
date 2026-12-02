#pragma once
#include "core/Types.h"

#include <map>
#include <vector>

namespace gsscoop::core
{

// Who uses which station. On the host it is the authority (first claim wins); on a client it mirrors
// the host's LockState messages.
class LockTable
{
  public:
    // True if the player now holds the station (it was free or already theirs).
    bool claim(NetId station, PlayerId player);
    // True if the player held it and it is now free.
    bool release(NetId station, PlayerId player);
    // Frees everything a leaving player held and returns those stations.
    std::vector<NetId> release_all(PlayerId player);
    void set(NetId station, PlayerId holder);

    PlayerId holder(NetId station) const;
    bool blocked_for(NetId station, PlayerId player) const;
    const std::map<NetId, PlayerId>& held() const { return m_holders; }
    void clear() { m_holders.clear(); }

  private:
    std::map<NetId, PlayerId> m_holders;
};

} // namespace gsscoop::core
