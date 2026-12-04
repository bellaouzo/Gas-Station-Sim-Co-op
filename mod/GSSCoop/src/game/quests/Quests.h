#pragma once
// Reads and drives the game's UQuestSubsystem (docs/systems/quests.md). Game thread only; the objects
// returned are only good until the next frame.
#include "core/protocol/QuestMessages.h"
#include "game/mirror/MirrorTargets.h"

#include <cstdint>
#include <string>
#include <vector>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

class Quests
{
  public:
    struct Live
    {
        core::QuestLine line;
        RC::Unreal::UObject* objective{};
    };

    // Every running quest line; empty without a quest subsystem.
    std::vector<Live> read(double now);
    void reset() { m_cache.clear(); }
    // Whether the subsystem's FinishedObjectives holds this objective class.
    bool finished(const std::string& objective_class, double now);

    // a UCountableObjectiveBase
    static bool counts(RC::Unreal::UObject* objective);
    // Objectives whose events only happen on the host (customers, time, the shared tank). Anything else
    // is a player's action, which may happen on a client's machine.
    static bool host_decides(RC::Unreal::UObject* objective);

    static bool set_progress(RC::Unreal::UObject* objective, std::int32_t progress, std::int32_t max, bool anim);
    static bool add_progress(RC::Unreal::UObject* objective, std::int32_t added);
    // Through ProcessEvent, so the mod's own FinishObjective hooks see it.
    static bool finish(RC::Unreal::UObject* objective);
    // Takes the actions that pay, fill the shared tank or start station events out of the objective's start
    // and finish lists for good, so a client running them doesn't pay twice. Returns how many it took.
    static int drop_rewards(RC::Unreal::UObject* objective);

  private:
    SingletonCache m_cache;
};

std::string short_name(const std::string& path);

} // namespace gsscoop::game
