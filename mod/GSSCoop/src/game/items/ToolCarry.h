#pragma once
// Tools in other players' hands (docs/systems/interaction.md, "Tools in hand"). Each machine reports the
// meshes of the tool its player holds (HandleActor is an AKeyItem) and how they sit in the tool; the others
// show mesh-only copies in that player's puppet's right hand. A real tool actor would add HUD widgets and take input
// there, so what a tool does is left to the systems it affects. Game thread only.
#include "core/protocol/ItemMessages.h"
#include "core/sync/ToolHold.h"
#include "core/sync/ToolSync.h"
#include "game/SyncSystem.h"
#include "ToolBodyAnim.h"
#include "ToolHand.h"
#include "ToolMeshes.h"
#include "ToolPartPool.h"

#include <cstdint>
#include <map>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

class PuppetManager;

class ToolCarry final : public SyncSystem
{
  public:
    explicit ToolCarry(const PuppetManager& puppets) : m_puppets(puppets) {}

    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* local_pawn, double now) override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    void on_left(SyncContext& ctx, core::PlayerId id) override;
    // Host: the tool this player holds, null for none.
    const core::ToolCarryMsg* holding(core::PlayerId id) const { return m_board.find(id); }

  private:
    struct Copy
    {
        core::ToolCarryMsg state;
        std::vector<ToolCopyPart> parts; // one per state part; no actor where the mesh won't load
        bool spawned{};
        bool animated{};                   // the parts play the state's animations
        RC::Unreal::FWeakObjectPtr puppet; // the one they are attached to
        bool scaled{};                     // the state's scales are applied
        bool failed{};                     // logged once per tool
        core::ToolHold hold;
        core::Box bounds; // of all parts, from the tool's root
        int down{-1};     // core::down_end
        core::ToolUseClock use;
        bool use_logged{};
    };

    // Meshes are found again now and then: items load theirs in the background.
    static constexpr double k_rescan_interval = 1.0;

    void on_carry(SyncContext& ctx, core::PlayerId from, const core::ToolCarryMsg& msg);
    void on_pose(SyncContext& ctx, core::PlayerId from, const core::ToolPoseMsg& msg);
    // The player a ToolCarry or ToolPose is about, or k_no_player for one to drop.
    core::PlayerId holder_of(SyncContext& ctx, core::PlayerId from, core::PlayerId sender) const;
    void send_local(SyncContext& ctx);
    void read_local(RC::Unreal::UObject* pawn, double now);
    void read_use(RC::Unreal::UObject* pawn, RC::Unreal::UObject* tool);
    void show(RC::Unreal::UWorld* world, core::PlayerId id, Copy& copy, double now);
    void spawn_copy(RC::Unreal::UWorld* world, core::PlayerId id, Copy& copy);
    void animate(core::PlayerId id, Copy& copy);
    void place(core::PlayerId id, RC::Unreal::UObject* puppet, Copy& copy, double now);
    void clear_parts(Copy& copy);
    void remove(core::PlayerId id);

    const PuppetManager& m_puppets;
    core::ToolReporter m_reporter;
    core::ToolBoard m_board;                 // host
    core::StreamSet<core::PlayerId> m_relay; // host: what it passed on for each player
    core::SeqGate<core::PlayerId> m_newest;  // ToolCarry and ToolPose
    // ToolCarry alone: a reliable one that a newer unreliable ToolPose overtook still carries the tool.
    core::SeqGate<core::PlayerId> m_newest_full;
    core::ToolCarryMsg m_local;
    RC::Unreal::FWeakObjectPtr m_local_tool;
    std::vector<RC::Unreal::FWeakObjectPtr> m_local_meshes;
    std::vector<ToolPartPaths> m_local_paths; // one per mesh
    double m_rescan_at{};
    double m_pose_at{};        // when the tool's pose is read next
    std::size_t m_described{}; // meshes the last tool log line covered
    std::string m_logged_tool;
    bool m_pressed{};
    std::uint8_t m_uses{};
    RC::Unreal::FWeakObjectPtr m_use_logged; // the last tool whose first use was logged
    std::map<core::PlayerId, Copy> m_copies;
    ToolPartPool m_pool;
    PuppetHands m_hands;
    ToolBodyAnim m_body;
};

} // namespace gsscoop::game
