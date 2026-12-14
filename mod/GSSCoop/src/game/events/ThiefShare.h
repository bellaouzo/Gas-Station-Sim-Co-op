#pragma once
// The warehouse thief (docs/systems/quests.md, "Implemented: the thief's note"). Host: what its
// WBP_MagazineThief_C took goes out as ThiefLoot; the stock goes through the warehouse sync. Client: its own
// event is skipped (ClientAuthority), StealProducts never takes stock here, and the host's note is shown
// once the player is free. Game thread only.
#include "core/HookTable.h"
#include "core/sync/ThiefSync.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/SyncSystem.h"

#include <cstddef>
#include <optional>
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

class HookCall;

class ThiefShare final : public SyncSystem
{
  public:
    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    // client: shows the next note when it can
    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn, double now) override;
    void dump_state(std::vector<std::string>& out, double now) const override;

  private:
    void host_stole(RC::Unreal::UObject* widget);
    bool client_steal(HookCall& call);
    void on_loot(const core::ThiefLootMsg& msg, double now);
    bool hook_ready();
    bool note_open() const;
    bool show(const core::ThiefLootMsg& note);
    void fill(RC::Unreal::UObject* widget, RC::Unreal::UObject* controller, const core::ThiefLootMsg& note);

    HookRegistry* m_hooks{};
    std::optional<core::HookId> m_steal_hook;
    ReplicaSpawner m_classes;
    core::ThiefNotes m_notes;                   // client
    std::vector<core::ThiefLootMsg> m_outgoing; // host
    RC::Unreal::FWeakObjectPtr m_widget;        // client: the note shown last
    RC::Unreal::UObject* m_building{};          // client: the note being added to the viewport
    bool m_reported{};                          // client: its StealProducts reported a theft
    bool m_show{};
    std::size_t m_sent{};
    std::size_t m_shown{};
    std::size_t m_dropped_logged{};
};

} // namespace gsscoop::game
