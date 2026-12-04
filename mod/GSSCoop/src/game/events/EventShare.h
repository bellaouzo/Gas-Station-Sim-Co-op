#pragma once
// The host's sandstorm and the ruins it leaves (docs/systems/events.md). Clients never roll their own
// (ClientAuthority); they run the host's event and spawn or clear ruins to match. Game thread only.
#include "core/Every.h"
#include "core/sync/EventSync.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/mirror/MirrorTargets.h"
#include "game/SyncSystem.h"

#include <map>
#include <string>

namespace gsscoop::game
{

class EventShare final : public SyncSystem
{
  public:
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override;
    std::string dump() const override;

  private:
    void host_tick(SyncContext& ctx);
    void client_events(SyncContext& ctx);
    void client_ruins(SyncContext& ctx);
    std::map<core::NetId, RC::Unreal::UObject*> ruin_spawners(SyncContext& ctx) const;

    core::EventHost m_host;
    core::EventClient m_client;
    core::RuinHost m_ruin_host;
    core::RuinClient m_ruin_client;
    SingletonCache m_singletons;
    ReplicaSpawner m_classes;
    core::Every m_check{1.0};
};

} // namespace gsscoop::game
