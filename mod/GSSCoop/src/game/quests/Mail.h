#pragma once
// The game's mail history, AGSSGameState.QuestHistory (docs/systems/quests.md). Game thread only.
#include "core/sync/MailSync.h"
#include "game/mirror/MirrorTargets.h"

#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::game
{

class Mail
{
  public:
    // False, after one error line, if the history isn't laid out as expected.
    bool check_layout(std::string_view system) const;
    // Empty without a game state.
    std::vector<core::MailEntry> read(double now);
    // Marks these read in the history and in an open PC mail list. Returns how many entries changed.
    int mark_read(const std::vector<std::string>& mails, double now);
    // Removes the HUD's "new mail" side notification, if it shows. Returns whether it did.
    bool clear_notification(double now);
    // The HUD still lists the red dot tag of one of these mails.
    std::string red_dot_left(const std::vector<std::string>& mails, double now);
    void reset() { m_cache.clear(); }

  private:
    static constexpr int k_max_notification_calls = 20;

    // the "new mail" line of the notification manager, or null
    RC::Unreal::UObject* mail_notification(RC::Unreal::UObject* manager) const;

    SingletonCache m_cache;
};

} // namespace gsscoop::game
