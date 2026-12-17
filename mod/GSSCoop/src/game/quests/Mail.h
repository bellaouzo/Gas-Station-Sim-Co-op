#pragma once
// The game's mail history, AGSSGameState.QuestHistory (docs/systems/quests.md). Game thread only.
#include "core/sync/MailSync.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/mirror/MirrorTargets.h"

#include <cstdint>
#include <optional>
#include <set>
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
    // A number that changes when the history's mails or their read marks do, without building a path;
    // nullopt where read() gives nothing.
    std::optional<std::uint64_t> stamp(double now);
    // Appends these to the history, as the game adds DLC mail, without the arrival events that start or
    // finish objectives. Classes that aren't loadable mail are skipped. nullopt without a game state.
    std::optional<std::vector<core::MailListEntry>> add(const std::vector<core::MailListEntry>& mails, double now);
    // The "new mail" side notification, once per mail, as an arrival shows it.
    void notify(int mails, double now);
    // The game clock, for mail that arrives now.
    std::optional<core::EventClock> clock(double now);
    // Marks these read in the history and in an open PC mail list. Returns how many entries changed.
    int mark_read(const std::vector<std::string>& mails, double now);
    // Removes the HUD's "new mail" side notification, if it shows. Returns whether it did.
    bool clear_notification(double now);
    // The HUD still lists the red dot tag of one of these mails.
    std::string red_dot_left(const std::vector<std::string>& mails, double now);
    void reset()
    {
        m_cache.clear();
        m_skipped.clear();
    }

  private:
    static constexpr int k_max_notification_calls = 20;

    // the "new mail" line of the notification manager, or null
    RC::Unreal::UObject* mail_notification(RC::Unreal::UObject* manager) const;

    RC::Unreal::UClass* mail_class(const std::string& path);

    SingletonCache m_cache;
    ReplicaSpawner m_classes;
    std::set<std::string> m_skipped; // loaded, but not mail
};

} // namespace gsscoop::game
