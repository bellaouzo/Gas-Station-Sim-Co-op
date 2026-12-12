#pragma once
#include "core/protocol/KeyPickupMessages.h"

#include <set>
#include <string>
#include <vector>

namespace gsscoop::core
{

// The pure part of key pickup sync (docs/systems/key_pickup.md). Each pickup counts once, whoever took it
// and however often it is reported.
class KeyPickupSync
{
  public:
    // host: true the first time a pickup is taken
    bool take(const KeyPickup& p);
    const std::vector<KeyPickup>& taken() const { return m_taken; }
    bool is_taken(const std::string& pickup) const { return m_paths.contains(pickup); }

    // client: the host's list; returns the entries this machine hasn't handled yet, in the host's order
    std::vector<KeyPickup> receive(const std::vector<KeyPickup>& list);

    // client: true once per pickup its own player took, so the report goes to the host once
    bool report(const std::string& pickup);

    void reset();

  private:
    std::vector<KeyPickup> m_taken;
    std::set<std::string> m_paths;
    std::set<std::string> m_reported;
};

} // namespace gsscoop::core
