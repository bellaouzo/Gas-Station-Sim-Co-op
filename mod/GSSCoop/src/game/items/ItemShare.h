#pragma once
// Products in players' hands, dropped and thrown (docs/systems/interaction.md, "Implemented: held items").
// The host names every item and decides who holds it; the machine that moves an item streams its pose.
// Game thread only.
#include "core/Every.h"
#include "core/protocol/ItemMessages.h"
#include "core/sync/ItemTable.h"
#include "game/SyncSystem.h"
#include "HeldItems.h"
#include "ItemReplicas.h"

#include <cstdint>
#include <map>
#include <optional>
#include <set>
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

class EntityRegistry;
class HookRegistry;

class ItemShare final : public SyncSystem
{
  public:
    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;

    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn, double now) override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    void on_left(SyncContext& ctx, core::PlayerId id) override; // host
    std::string unsaved() const override;
    // A shared item: the item sync keeps an actor for it on every machine.
    bool shared(RC::Unreal::UObject* item) const { return m_replicas.bound(item); }
    // In a hand or in the air: this machine moves it, or its copy follows another player's.
    bool moving(RC::Unreal::UObject* item) const { return m_held.moves(item) || m_replicas.following(item); }
    // Host: the shared items in this player's hands.
    std::vector<core::NetId> held_by(core::PlayerId id) const;
    // Host: the item's class while it is still the host's since a leaving player's hands let it go; nullopt
    // once it is gone or someone else took it.
    std::optional<std::string> left_with_host(core::NetId id) const;
    // Client: picks this machine's copy of the item up the way a click does. nullopt while there is no copy
    // here yet; false if the hands are full or the game didn't take it.
    std::optional<bool> pick_up(core::NetId id, RC::Unreal::UObject* pawn);

  private:
    void on_announce(SyncContext& ctx, core::PlayerId from, const core::ItemAnnounceMsg& msg); // host
    void on_update(SyncContext& ctx, core::PlayerId from, const core::ItemUpdateMsg& msg);     // host
    void on_spawn(const core::ItemSpawnMsg& msg);                                              // client
    void on_state(const core::ItemStateMsg& msg);                                              // client
    void on_transforms(SyncContext& ctx, core::PlayerId from, const core::ItemTransformsMsg& msg);
    void on_gone(SyncContext& ctx, core::PlayerId from, core::NetId id);

    // Save-loaded items lie at the same spot on every machine; this allows for a small nudge.
    static constexpr float k_origin_tolerance_cm = 25.f;

    bool host() const { return m_role == core::Role::Host; }
    bool refuses(RC::Unreal::UObject* item);
    void report(SyncContext& ctx, OwnedItem& item);
    void report_new(SyncContext& ctx, OwnedItem& item);
    void report_phase(SyncContext& ctx, OwnedItem& item);
    void send_poses(SyncContext& ctx, double now);
    void check_copies(SyncContext& ctx);
    // This machine's copy: the one lying at origin if from_world and there is one, else a new one.
    void make_copy(core::NetId id, const core::ItemRecord& record, bool from_world, const core::Vec3& origin);
    // Sets up this machine's copy of an item it doesn't move.
    void show(core::NetId id);
    void lose(core::NetId id, core::PlayerId to);
    core::ItemSpawnMsg spawn_msg(core::NetId id, std::uint32_t token, bool from_world, const core::Vec3& origin) const;
    core::NetId twin_of(const core::ItemAnnounceMsg& msg) const;
    void spawn_test(RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn, double now);
    void claim_twin(SyncContext& ctx, core::PlayerId from, core::NetId id, const core::ItemAnnounceMsg& msg);

    struct Origin
    {
        std::string item_class;
        core::Vec3 pos;
        double at{};
    };

    core::ItemTable m_table;
    HeldItems m_held;
    ItemReplicas m_replicas;
    EntityRegistry* m_entities{};
    RC::Unreal::FWeakObjectPtr m_world;
    RC::Unreal::FWeakObjectPtr m_pawn;
    core::PlayerId m_local{core::k_no_player};
    double m_now{};
    core::Every m_send{core::k_send_interval};
    core::Every m_check{1.0};
    std::uint32_t m_next_token{};
    std::uint32_t m_seq{};
    // Host: where recently picked items lay, so a second player grabbing the same one at once gets that id.
    std::map<core::NetId, Origin> m_origins;
    std::set<core::NetId> m_refusal_logged;
    std::set<core::NetId> m_respawned; // copies already spawned again once after this game destroyed them
    int m_test_step{};
    double m_test_at{};
    RC::Unreal::FWeakObjectPtr m_test_actor;
};

} // namespace gsscoop::game
