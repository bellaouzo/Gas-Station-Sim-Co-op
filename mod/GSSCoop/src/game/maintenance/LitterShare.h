#pragma once
// Trash and dirt lying in the world (docs/systems/maintenance.md, "Implemented: trash and dirt"). The host
// names every piece and tells everyone when one appears or goes; a client's cleanup goes to the host as an
// action. A piece a broom knocks about is streamed by the machine that moved it. Game thread only.
#include "core/Every.h"
#include "core/protocol/LitterMessages.h"
#include "core/session/Actions.h"
#include "core/sync/LitterPushes.h"
#include "core/sync/LitterSync.h"
#include "game/SyncSystem.h"
#include "LitterActors.h"

#include <cstddef>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace gsscoop::game
{

class ItemShare;
class PlayerActions;

class LitterShare final : public SyncSystem
{
  public:
    LitterShare(PlayerActions& actions, const ItemShare& items) : m_actions(actions), m_items(items) {}

    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;

    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn, double now) override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    void on_left(SyncContext& ctx, core::PlayerId id) override;
    std::string dump() const override;

  private:
    // Matching allows for a nudge from physics after a load or a spawn.
    static constexpr float k_match_cm = 50.f;
    static constexpr float k_announce_match_cm = 100.f;
    static constexpr double k_scan_interval = 1.0;
    // While a piece waits for its name: one that just appeared is shared within a few of these.
    static constexpr double k_busy_scan_interval = 0.25;
    // A client's own new piece waits this long for the host's name before it is announced.
    static constexpr double k_stranger_grace = 2.0;
    // A new piece is named once it has moved less than this between two scans.
    static constexpr float k_settled_cm = 5.f;

    bool host() const { return m_role == core::Role::Host; }
    void scan_now();
    std::vector<core::NetId> vanished() const;
    void host_scan(SyncContext& ctx, const std::vector<core::LitterSeen>& seen);
    void client_scan(SyncContext& ctx, const std::vector<core::LitterSeen>& seen);
    void client_bind(const std::vector<core::LitterSeen>& seen);
    void client_strangers(SyncContext& ctx, const std::vector<core::LitterSeen>& seen);
    void purge(const std::vector<core::LitterSeen>& strangers);
    void report_clean(SyncContext& ctx, core::NetId id);
    void name_wall(core::EntityHandle handle, core::LitterRecord& record); // host, graffiti

    core::ActionReply on_clean(core::PlayerId from, core::NetId id);                             // host
    void on_announce(SyncContext& ctx, core::PlayerId from, const core::LitterAnnounceMsg& msg); // host
    void on_spawn(const core::LitterSpawnMsg& msg);                                              // client
    void on_gone(core::NetId id);                                                                // client
    void on_synced(const core::LitterSyncedMsg& msg);                                            // client

    // Pieces a broom knocks about (LitterPush.cpp).
    void on_physics(RC::Unreal::UObject* actor);
    void send_pushes(SyncContext& ctx);
    void on_push(SyncContext& ctx, core::PlayerId from, core::LitterPushMsg msg);
    void glide_copies();
    void forget(core::NetId id);

    PlayerActions& m_actions;
    const ItemShare& m_items;
    core::LitterSync m_table;
    LitterActors m_actors;
    RC::Unreal::FWeakObjectPtr m_world;
    core::PlayerId m_local{core::k_no_player};
    double m_now{};
    core::Every m_scan{k_scan_interval};
    core::Every m_busy_scan{k_busy_scan_interval};
    bool m_unnamed{}; // the last scan left a piece waiting for its name
    core::LitterPushes m_pushes;
    core::Every m_push_send{core::LitterPushes::k_interval};
    std::vector<core::NetId> m_cleaned; // host: removed by a client's action, still to announce
    bool m_synced{};                    // client: the host's snapshot has arrived
    bool m_purge_due{};                 // client: remove this game's own pieces the host doesn't have
    std::size_t m_spawned{};
    std::size_t m_removed{};
    std::size_t m_pushed{};
};

} // namespace gsscoop::game
