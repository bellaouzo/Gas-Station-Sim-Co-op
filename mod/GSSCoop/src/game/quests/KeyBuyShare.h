#pragma once
// Key items bought in the PC Tools tab (docs/systems/key_pickup.md): the trash bag, paint roller, broom,
// hammer and the rest. When one player buys one, every player gets it in their own ItemInventory with the
// game's new item popup; the buyer alone pays. The host keeps the list for joiners. Game thread only.
#include "core/Every.h"
#include "core/sync/KeyBuySync.h"
#include "game/engine/CachedObject.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/SyncSystem.h"
#include "KeyItemGrant.h"
#include "NewItemPopup.h"

#include <string>
#include <vector>

namespace gsscoop::game
{

class HookCall;
class Notices;

class KeyBuyShare final : public SyncSystem
{
  public:
    explicit KeyBuyShare(Notices& notices) : m_notices(notices) {}

    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    std::string dump() const override;

  private:
    void on_unlocked(HookCall& call);
    void bought(SyncContext& ctx, const std::string& item, core::PlayerId by);
    void on_report(SyncContext& ctx, core::PlayerId from, const core::KeyItemBoughtMsg& msg); // host
    void on_list(SyncContext& ctx, const core::KeyItemsBoughtMsg& msg);                       // client
    // false while there is no player or the save is still loading; try again later
    bool grant(const std::string& item, double now);
    bool is_key_item(const std::string& item);

    Notices& m_notices;
    core::KeyBuySync m_sync;
    KeyItemGrant m_grants;
    NewItemPopup m_popup;
    ReplicaSpawner m_classes;
    SingletonCache m_singletons;
    std::vector<std::string> m_bought_here; // seen by the hook, sent on the next tick
    std::vector<std::string> m_pending;     // bought elsewhere, not given here yet
    core::Every m_poll{0.5};
    std::size_t m_granted{};
};

} // namespace gsscoop::game
