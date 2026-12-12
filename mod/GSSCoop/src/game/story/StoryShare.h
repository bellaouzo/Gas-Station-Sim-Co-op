#pragma once
// Story moments of the tutorial for every player (docs/systems/quests.md, "Implemented: story moments"):
// the uncle's phone calls, the prologue's biker scene, the booth's ring and the VIP's marker. Quest progress
// itself stays with QuestShare. Game thread only.
#include "core/Every.h"
#include "core/protocol/StoryMessages.h"
#include "core/sync/StorySync.h"
#include "game/SyncSystem.h"
#include "PhoneCalls.h"
#include "PrologueScene.h"
#include "VipMarker.h"

#include <string>
#include <vector>

namespace gsscoop::game
{

class CustomerShare;

class StoryShare final : public SyncSystem
{
  public:
    explicit StoryShare(CustomerShare& customers) : m_vip(customers) {}

    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* local_pawn, double now) override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    std::string dump() const override;

  private:
    void on_cue(SyncContext& ctx, core::PlayerId from, core::StoryCueMsg cue);
    void play(const core::StoryCueMsg& cue, double now);
    void send_own(core::StoryCueKind kind, std::uint8_t arg, bool flag);
    void host_poll(SyncContext& ctx);
    void client_poll(double now);

    PhoneCalls m_phone;
    PrologueScene m_scene{m_phone};
    VipMarker m_vip;
    core::CueLog m_cues;
    core::RingDebounce m_ring;
    core::RingFollow m_follow;
    core::Every m_poll{0.5};
    core::StoryStateMsg m_state; // host: what clients last got; client: the host's
    bool m_have_state{};
    core::PlayerId m_local{core::k_no_player};
    std::vector<core::StoryCueMsg> m_outgoing; // this machine's own moments, sent on the next tick
    std::vector<core::StoryCueMsg> m_incoming; // other players', played on the next frame
    double m_now{};
};

} // namespace gsscoop::game
