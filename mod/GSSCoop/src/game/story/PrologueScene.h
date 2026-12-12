#pragma once
// The prologue's end (quest 32, "Answer the Call (3)"). Its objective spawns BikerTrigger_C, and the player
// who walks in gets beaten up by a biker and woken by the uncle: Player_AnimationManager_C:PrologueEnd, then
// the Uncle_Seq level sequence, whose end raises GlobalEventSubsystem.OnPrologEndSequanceFinished and finishes
// the objective. The game plays it only for that player, so every other player gets it too once they are
// free, and nobody is left locked if the scene breaks. Game thread only.
#include "core/sync/StorySync.h"
#include "game/quests/Quests.h"

#include <string>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class PhoneCalls;

class PrologueScene
{
  public:
    explicit PrologueScene(PhoneCalls& phone) : m_phone(phone) {}

    // PrologueEnd ran here. True when this machine's own trigger started it, not play().
    bool started(double now);
    // The scene's sequence ended here (Player_AnimationManager_C:Finishquest).
    void finished(double now) { m_plan.ended(now); }
    // Another player's scene.
    void request(double now);
    // A second walk into the trigger once the scene is here.
    bool trigger_blocked() const { return m_plan.played() || m_plan.pending(); }
    // A second call of quest 32's FinishObjective after it finished (a replayed scene's end): skip it, or it
    // would pay the loan out again.
    bool stale_finish(RC::Unreal::UObject* objective, double now);

    // Plays a requested scene once the player is free. On the host a scene given up finishes quest 32 itself.
    void update(RC::Unreal::UObject* pawn, bool host, double now);
    void reset();
    std::string describe() const;

  private:
    bool player_free(RC::Unreal::UObject* pawn) const;
    bool play(RC::Unreal::UObject* pawn, double now);
    void give_up(bool host, double now);
    void unlock(RC::Unreal::UObject* pawn);

    PhoneCalls& m_phone;
    core::ScenePlan m_plan;
    Quests m_quests;
    bool m_calling{};
    bool m_logged_busy{};
    bool m_logged_failure{};
};

} // namespace gsscoop::game
