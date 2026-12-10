#pragma once
// Sand dunes Rudy digs (ARuins, docs/systems/vehicles.md). Digging lowers a dune's stage in the digger's game;
// a client's dig goes to the host, which applies it and sends it on. Which storm dunes exist is EventShare's.
// Game thread only.
#include "core/Every.h"
#include "core/protocol/VehicleMessages.h"
#include "game/SyncSystem.h"

#include <map>
#include <set>
#include <vector>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class EntityRegistry;

class DuneShare final : public SyncSystem
{
  public:
    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override;

  private:
    void dug(RC::Unreal::UObject* dune, int stage);
    void on_stage(SyncContext& ctx, core::PlayerId from, const core::DuneStageMsg& msg);
    bool apply(core::NetId id, int stage);

    EntityRegistry* m_entities{};
    std::vector<core::DuneStageMsg> m_outgoing;
    std::set<core::NetId> m_missing_logged;
    // Stages for dunes not here yet (a storm's dune spawns a moment after it is named), tried again.
    std::map<core::NetId, int> m_pending;
    core::Every m_retry{2.0};
    bool m_applying{};
};

} // namespace gsscoop::game
