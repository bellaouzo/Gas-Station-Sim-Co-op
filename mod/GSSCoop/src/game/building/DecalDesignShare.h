#pragma once
// Sticker designs bought in the airbrush picker (docs/systems/tools.md, "Implemented: sticker designs"). The
// station has one list, kept in the host's save: a design bought on any machine is added on every machine.
// The buyer's wallet change pays for it through the shared wallet. Game thread only.
#include "core/Every.h"
#include "core/protocol/DecalMessages.h"
#include "core/sync/DecalDesignSync.h"
#include "game/engine/CachedObject.h"
#include "game/SyncSystem.h"

#include <set>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace gsscoop::game
{

class DecalDesignShare final : public SyncSystem
{
  public:
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    std::string dump() const override;

  private:
    void bought_here(SyncContext& ctx, const std::vector<core::DecalDesign>& fresh);
    void on_report(SyncContext& ctx, core::PlayerId from, const core::DecalDesignBoughtMsg& msg); // host
    void on_list(SyncContext& ctx, const core::DecalDesignsMsg& msg);                             // client
    // Adds the session's designs this game's list lacks.
    void apply(RC::Unreal::UObject* state, const std::vector<core::DecalDesign>& here);
    void apply_now(double now);
    RC::Unreal::UObject* game_state(double now);

    core::DecalDesignSync m_sync;
    SingletonCache m_singletons;
    RC::Unreal::FWeakObjectPtr m_based_on; // the game state the list was last read from
    std::set<std::string> m_failed;        // couldn't be added here; logged once each
    core::Every m_poll{0.5};
    std::size_t m_added{};
};

} // namespace gsscoop::game
