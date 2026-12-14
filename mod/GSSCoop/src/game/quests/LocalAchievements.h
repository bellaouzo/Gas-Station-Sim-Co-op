#pragma once
// One-off achievements this machine's player earned by a purchase or order the host made for them, granted
// on this machine's achievement manager as the game's own screen would have (docs/systems/quests.md,
// "Implemented: achievements for purchases"). Game thread only.
#include "core/sync/Achievements.h"

#include <string>

namespace gsscoop::game
{

class LocalAchievements
{
  public:
    explicit LocalAchievements(const char* system) : m_system(system) {}

    // AchievementManager:NativeHandleAchievement, once per name until clear. why is for the log.
    bool grant(const std::string& name, const std::string& why);
    void clear() { m_ledger.clear(); }

  private:
    const char* m_system;
    core::AchievementLedger m_ledger;
};

} // namespace gsscoop::game
