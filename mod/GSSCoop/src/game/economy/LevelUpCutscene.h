#pragma once
// The host's popularity level-up cutscene, played on a client. The level arrives through the field mirror,
// which never fires the game's level-up event, so the client adds that level's event display itself. The
// award maps the event would unlock come from the host through the building sync, so nothing else runs.
// Game thread only.
#include "core/sync/PopularitySync.h"
#include "game/engine/CachedObject.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class LevelUpCutscene
{
  public:
    // The mirror wrote the host's popularity and redrew the HUD.
    void redrawn() { m_redrawn = true; }
    void tick(double now);
    void reset();
    std::size_t played() const { return m_played; }

  private:
    // PopularityAwardsData.RewardPerLevel[level]: the event display class and the first map it unlocks.
    struct Reward
    {
        RC::Unreal::UObject* event{};
        std::string map;
    };

    std::optional<Reward> reward(std::int32_t level, double now);
    bool map_here(const std::string& map, double now);
    void play(std::int32_t level, RC::Unreal::UObject* event, double now);

    core::LevelUpWatch m_watch;
    SingletonCache m_singletons;
    bool m_redrawn{};
    bool m_layout_logged{};
    std::size_t m_played{};
};

} // namespace gsscoop::game
