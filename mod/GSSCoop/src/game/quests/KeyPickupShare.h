#pragma once
// Key items lying in the level (docs/systems/key_pickup.md): the tutorial's jerry can, lockpick and
// warehouse key (PickUpItem_Base_C). When one player picks one up, every player gets the item in their own
// ItemInventory and the pickup goes on every machine; the host keeps the list for joiners. Game thread only.
#include "core/Every.h"
#include "core/sync/KeyPickupSync.h"
#include "game/engine/CachedObject.h"
#include "game/players/LocalPlayer.h"
#include "game/SyncSystem.h"

#include <map>
#include <optional>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace gsscoop::game
{

class Notices;

class KeyPickupShare final : public SyncSystem
{
  public:
    explicit KeyPickupShare(Notices& notices) : m_notices(notices) {}

    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    std::string dump() const override;

  private:
    struct Watched
    {
        RC::Unreal::FWeakObjectPtr actor;
        std::string item;
    };

    void scan(double now);
    void poll(SyncContext& ctx);
    void taken(SyncContext& ctx, const core::KeyPickup& pickup, core::PlayerId by);
    void on_report(SyncContext& ctx, core::PlayerId from, const core::KeyPickupTakenMsg& msg); // host
    void on_list(SyncContext& ctx, const core::KeyPickupsMsg& msg);                            // client
    // false while there is no player or the save is still loading; try again later
    bool grant(const core::KeyPickup& pickup, double now);
    void remove_pickup(const std::string& path);
    std::optional<bool> has_item(const std::string& item, double now);

    Notices& m_notices;
    core::KeyPickupSync m_sync;
    std::map<std::string, Watched> m_pickups; // by path, while they lie here
    std::vector<core::KeyPickup> m_pending;   // taken elsewhere, not granted here yet
    LocalPlayer m_local;
    SingletonCache m_singletons;
    core::Every m_scan{5.0};
    core::Every m_poll{0.5};
    std::size_t m_granted{};
};

} // namespace gsscoop::game
