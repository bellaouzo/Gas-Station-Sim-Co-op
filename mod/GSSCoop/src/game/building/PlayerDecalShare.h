#pragma once
// Stickers sprayed with the airbrush (docs/systems/tools.md, "Implemented: airbrush stickers"). The host names
// every sticker and tells everyone when one appears or goes; a client's own sticker is announced to the host
// and its removal is an action. Game thread only.
#include "core/Every.h"
#include "core/protocol/DecalMessages.h"
#include "core/session/Actions.h"
#include "core/sync/PlayerDecalSync.h"
#include "game/SyncSystem.h"
#include "PlayerDecals.h"

#include <cstddef>
#include <set>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace gsscoop::game
{

class PlayerActions;

class PlayerDecalShare final : public SyncSystem
{
  public:
    explicit PlayerDecalShare(PlayerActions& actions) : m_actions(actions) {}

    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;

    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn, double now) override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    std::string dump() const override;

  private:
    // Both games loaded the same save, so a sticker is where the host's is to well under this.
    static constexpr float k_match_cm = 10.f;
    static constexpr double k_scan_interval = 1.0;
    // A client's own new sticker waits this long for the host's name before it is announced.
    static constexpr double k_stranger_grace = 2.0;
    static constexpr float k_settled_cm = 1.f;

    bool host() const { return m_role == core::Role::Host; }
    void host_scan(SyncContext& ctx, const std::vector<core::LitterSeen>& seen);
    void client_scan(SyncContext& ctx, const std::vector<core::LitterSeen>& seen);
    void client_bind(const std::vector<core::LitterSeen>& seen);
    void client_strangers(SyncContext& ctx, const std::vector<core::LitterSeen>& seen);
    void purge(const std::vector<core::LitterSeen>& strangers);
    void report_removed(SyncContext& ctx, core::NetId id);

    core::ActionReply on_remove(core::PlayerId from, core::NetId id);                                 // host
    void on_announce(SyncContext& ctx, core::PlayerId from, const core::PlayerDecalAnnounceMsg& msg); // host
    void on_spawn(const core::PlayerDecalSpawnMsg& msg);                                              // client
    void on_gone(core::NetId id);                                                                     // client
    void on_synced(const core::PlayerDecalsSyncedMsg& msg);                                           // client

    PlayerActions& m_actions;
    core::PlayerDecalSync m_table;
    PlayerDecals m_decals;
    RC::Unreal::FWeakObjectPtr m_world;
    core::PlayerId m_local{core::k_no_player};
    double m_now{};
    core::Every m_scan{k_scan_interval};
    std::vector<core::NetId> m_removed_by_client; // host: still to announce
    std::set<core::NetId> m_tried;                // client: spawned here once already
    std::set<core::EntityHandle> m_unread;        // host: stickers whose look could not be read, logged once
    bool m_synced{};                              // client: the host's snapshot has arrived
    bool m_purge_due{};                           // client: remove this game's own stickers the host doesn't have
    std::size_t m_spawned{};
    std::size_t m_removed{};
};

} // namespace gsscoop::game
