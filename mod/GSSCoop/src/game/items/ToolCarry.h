#pragma once
// Tools in other players' hands (docs/systems/interaction.md, "Tools in hand"). Each machine reports the
// meshes of the tool its player holds (HandleActor is an AKeyItem) and where they sit; the others show
// mesh-only copies on that player's puppet. A real tool actor would add HUD widgets and take input there,
// so what a tool does is left to the systems it affects. Game thread only.
#include "core/sync/ToolSync.h"
#include "game/SyncSystem.h"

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

  private:
    struct Copy
    {
        core::ToolCarryMsg state;
        std::vector<RC::Unreal::FWeakObjectPtr> parts; // one per state part; empty where the mesh won't load
        bool spawned{};
        RC::Unreal::FWeakObjectPtr puppet; // the one they are attached to
        bool placed{};                     // the state's offsets are applied
        bool failed{};                     // logged once per tool
    };

    // Meshes are found again now and then: items load theirs in the background.
    static constexpr double k_rescan_interval = 1.0;

    void on_carry(SyncContext& ctx, core::PlayerId from, const core::ToolCarryMsg& msg);
    void read_local(RC::Unreal::UObject* pawn, double now);
    void show(RC::Unreal::UWorld* world, core::PlayerId id, Copy& copy);
    void clear_parts(Copy& copy);
    void remove(core::PlayerId id);

    const PuppetManager& m_puppets;
    core::ToolReporter m_reporter;
    core::ToolBoard m_board; // host
    core::ToolCarryMsg m_local;
    RC::Unreal::FWeakObjectPtr m_local_tool;
    std::vector<RC::Unreal::FWeakObjectPtr> m_local_meshes;
    double m_rescan_at{};
    std::string m_logged_tool;
    std::map<core::PlayerId, Copy> m_copies;
};

} // namespace gsscoop::game
