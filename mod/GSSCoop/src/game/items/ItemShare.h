#pragma once
// Products in players' hands, dropped and thrown (docs/systems/interaction.md, "Implemented: held items").
// The host names every item and decides who holds it; the machine that moves an item streams its pose.
// Game thread only.
#include "HeldItems.h"
#include "ItemReplicas.h"
#include "core/session/Session.h"
#include "core/sync/ItemTable.h"

#include <Unreal/FWeakObjectPtr.hpp>

#include <cstdint>
#include <map>
#include <set>
#include <string>

namespace RC::Unreal
{
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

class EntityRegistry;
class HookRegistry;

class ItemShare
{
  public:
    void install(HookRegistry& hooks);
    void start(core::Role role, EntityRegistry& entities);
    void stop();

    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn, double now);
    void tick(core::Session& session, double now);
    void on_join(core::Session& session, core::PlayerId id);                                          // host
    void on_left(core::Session& session, core::PlayerId id, double now);                              // host
    void on_announce(core::Session& session, core::PlayerId from, const core::ItemAnnounceMsg& msg);  // host
    void on_update(core::Session& session, core::PlayerId from, const core::ItemUpdateMsg& msg);      // host
    void on_spawn(const core::ItemSpawnMsg& msg);                                                     // client
    void on_state(const core::ItemStateMsg& msg);                                                     // client
    void on_transforms(core::Session& session, core::PlayerId from, const core::ItemTransformsMsg& msg,
                       double now);
    void on_gone(core::Session& session, core::PlayerId from, core::NetId id);

  private:
    // Save-loaded items lie at the same spot on every machine; this allows for a small nudge.
    static constexpr float k_origin_tolerance_cm = 25.f;

    bool host() const { return m_role == core::Role::Host; }
    bool refuses(RC::Unreal::UObject* item);
    void report(core::Session& session, OwnedItem& item);
    void report_new(core::Session& session, OwnedItem& item);
    void report_phase(core::Session& session, OwnedItem& item);
    void send_poses(core::Session& session, double now);
    void check_copies(core::Session& session);
    // This machine's copy: the one lying at origin if from_world and there is one, else a new one.
    void make_copy(core::NetId id, const core::ItemRecord& record, bool from_world, const core::Vec3& origin);
    // Sets up this machine's copy of an item it doesn't move.
    void show(core::NetId id);
    void lose(core::NetId id, core::PlayerId to);
    core::ItemSpawnMsg spawn_msg(core::NetId id, std::uint32_t token, bool from_world, const core::Vec3& origin) const;
    core::NetId twin_of(const core::ItemAnnounceMsg& msg) const;
    void spawn_test(RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn, double now);
    void claim_twin(core::Session& session, core::PlayerId from, core::NetId id, const core::ItemAnnounceMsg& msg);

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
    core::Role m_role{core::Role::Host};
    core::PlayerId m_local{core::k_no_player};
    bool m_running{};
    double m_now{};
    double m_next_send{};
    double m_next_check{};
    std::uint32_t m_next_token{};
    std::uint32_t m_seq{};
    // Host: where recently picked items lay, so a second player grabbing the same one at once gets that id.
    std::map<core::NetId, Origin> m_origins;
    std::set<core::NetId> m_refusal_logged;
    std::set<core::NetId> m_respawned;  // copies already spawned again once after this game destroyed them
    int m_test_step{};
    double m_test_at{};
    RC::Unreal::FWeakObjectPtr m_test_actor;
};

} // namespace gsscoop::game
