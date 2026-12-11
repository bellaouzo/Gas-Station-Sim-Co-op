#pragma once
// Which mail the station has read (docs/systems/quests.md, "Implemented: mail"). Mail is
// known by its class path, the same on every machine. Reading can't be undone, so the set only grows.
#include "core/protocol/MailMessages.h"

#include <set>
#include <span>
#include <string>
#include <vector>

namespace gsscoop::core
{

// One entry of the game's mail history.
struct MailEntry
{
    std::string mail;
    bool opened{};
    EventClock arrived;
};

class MailSync
{
  public:
    // Adds mail read somewhere; returns the ones that were new.
    std::vector<std::string> learn(std::span<const std::string> mails);
    // Mail opened in this game that the station set doesn't hold yet. They are learned here, so each is
    // returned once.
    std::vector<std::string> opened_here(std::span<const MailEntry> local);
    // Unread mail in this game that was read elsewhere.
    std::vector<std::string> to_mark(std::span<const MailEntry> local) const;
    // The set for MailRead, capped to fit the wire.
    std::vector<std::string> read_list() const;
    bool knows(const std::string& mail) const { return m_read.contains(mail); }
    void reset() { m_read.clear(); }

  private:
    std::set<std::string> m_read;
};

// Whether any mail in this game is still unread.
bool any_unread(std::span<const MailEntry> local);

} // namespace gsscoop::core
