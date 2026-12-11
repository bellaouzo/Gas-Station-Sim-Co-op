#pragma once
// Which mail exists on the station: the host's history is the list (docs/systems/quests.md, "Implemented:
// mail"). Clients add what they lack and keep mail only they have.
#include "core/protocol/MailMessages.h"
#include "MailSync.h"

#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

namespace gsscoop::core
{

class MailListSync
{
  public:
    // Host: the list to send when the history holds a mail class it didn't at the last call, or lost one.
    std::optional<std::vector<MailListEntry>> changed(std::span<const MailEntry> local);
    void reset() { m_sent.clear(); }

  private:
    std::set<std::string> m_sent;
};

// One entry per class, at most k_max_mails, the newest kept when there are more.
std::vector<MailListEntry> mail_list(std::span<const MailEntry> local);

// Host entries this game lacks, once each. They are opened if the host opened them or the station read them.
std::vector<MailListEntry> missing_mail(std::span<const MailEntry> local, std::span<const MailListEntry> host,
                                        const MailSync& read);

} // namespace gsscoop::core
