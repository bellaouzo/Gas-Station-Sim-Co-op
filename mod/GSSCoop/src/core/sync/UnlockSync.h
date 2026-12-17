#pragma once
// Unlock tags owned by the host (docs/systems/building.md, "Implemented: unlock tags"). The host sends every
// tag of its ActionManagerSubsystem; a client sets the ones its own game has in another state.
#include "core/protocol/UnlockMessages.h"

#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace gsscoop::core
{

// Red dots only mark what this player hasn't looked at yet, so they stay per machine.
bool synced_unlock_tag(std::string_view tag);

// Sorted by tag, without unsynced tags, duplicates (the first one counts) or empty names, and at most
// k_max_unlock_tags long.
std::vector<UnlockTag> normalize_unlocks(std::vector<UnlockTag> tags);

// Client: the host's entries this machine lacks or has in another state. Tags only this machine has are
// left alone. Both lists normalized.
std::vector<UnlockTag> unlock_changes(std::span<const UnlockTag> host, std::span<const UnlockTag> local);

// Host: the tags last sent.
class UnlockBroadcast
{
  public:
    // true when they differ from the last call's, which is then forgotten
    bool changed(const UnlockTagsMsg& now);
    // the tags changed() would take as no change
    bool same(const UnlockTagsMsg& now) const;
    void reset() { m_last.reset(); }
    const std::optional<UnlockTagsMsg>& last() const { return m_last; }

  private:
    std::optional<UnlockTagsMsg> m_last;
};

} // namespace gsscoop::core
