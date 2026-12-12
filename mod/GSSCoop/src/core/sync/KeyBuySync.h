#pragma once
#include "core/protocol/KeyPickupMessages.h"

#include <set>
#include <string>
#include <vector>

namespace gsscoop::core
{

// The pure part of sharing key items bought in the PC Tools tab (docs/systems/key_pickup.md). Each item
// counts once, whoever bought it and however often it is reported.
class KeyBuySync
{
  public:
    // host: true the first time an item is bought
    bool add(const std::string& item);
    const std::vector<std::string>& items() const { return m_items; }
    bool has(const std::string& item) const { return m_set.contains(item); }

    // client: the host's list; returns the items this machine hasn't handled yet, in the host's order. Its own
    // player's purchases are handled already.
    std::vector<std::string> receive(const std::vector<std::string>& list);

    // client: true once per item its own player bought, so the report goes to the host once
    bool report(const std::string& item);

    void reset();

  private:
    std::vector<std::string> m_items;
    std::set<std::string> m_set;
    std::set<std::string> m_reported;
};

} // namespace gsscoop::core
