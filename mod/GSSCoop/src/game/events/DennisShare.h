#pragma once
// Dennis, the graffiti artist the host's Event_Denis_C sends (docs/systems/events.md). Host: announces his
// pawn, streams his pose and voice lines (his montages go out through CustomerShare) and throws his stink
// bomb at clients' players too. Client: never spawns its own Dennis, shows a replica with no AI instead,
// and sends its player's hits on it to the host.
// Game thread only.
#include "core/Every.h"
#include "core/session/Actions.h"
#include "core/sync/DennisSync.h"
#include "core/sync/ItemMotion.h"
#include "core/Version.h"
#include "game/customers/replicas/CarReplicas.h"
#include "game/customers/replicas/WalkerReplicas.h"
#include "game/SyncSystem.h"

#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UFunction;
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

class CustomerShare;
class HookCall;
class PlayerActions;
class PuppetManager;

class DennisShare final : public SyncSystem
{
  public:
    DennisShare(PlayerActions& actions, CustomerShare& customers, const PuppetManager& puppets)
        : m_actions(actions), m_customers(customers), m_puppets(puppets)
    {
    }

    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    // client: spawn, move and animate the replica
    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn, double now) override;
    void dump_state(std::vector<std::string>& out, double now) const override;

    // Host: Dennis's id for his pawn, so his montages go out under it; k_no_entity for anything else.
    core::NetId dennis_id(core::EntityHandle pawn) const { return m_roster.id_of(pawn); }

  private:
    struct SentPose
    {
        core::PoseGate gate;
        std::uint8_t flags{};
    };
    struct Hit
    {
        core::NetId id{};
        float damage{};
    };

    void install_client_hooks(HookRegistry& hooks);
    void scan(SyncContext& ctx);
    void drop_dead(SyncContext& ctx);
    void send_poses(SyncContext& ctx, double now);
    void aim_bombs(SyncContext& ctx);
    void on_sound_played(HookCall& call, bool on_pawn);
    void on_sound_2d(HookCall& call);
    core::ActionReply on_hit(core::PlayerId from, core::NetId id, float damage);
    RC::Unreal::UObject* host_pawn(core::NetId id) const;

    void on_spawn(const core::DennisSpawnMsg& spawn);
    void on_gone(core::NetId id);
    void on_sound(const core::DennisSoundMsg& msg);
    void play(RC::Unreal::UObject* actor, const core::DennisSoundMsg& msg);
    void play_held(double now);
    bool own_sound(HookCall& call, bool on_pawn) const;
    bool on_damage(HookCall& call);
    bool replica(RC::Unreal::UObject* actor) const;
    void animate(double now);
    void remove_own();
    void send_hits(SyncContext& ctx);

    PlayerActions& m_actions;
    CustomerShare& m_customers;
    const PuppetManager& m_puppets;
    core::DennisRoster m_roster;
    std::unordered_map<core::EntityHandle, RC::Unreal::FWeakObjectPtr> m_pawns; // host
    std::map<core::NetId, SentPose> m_sent;                                     // host
    std::vector<core::DennisSoundMsg> m_sounds;                                 // host, to send
    core::DennisArrival m_arrival;                                              // host
    WalkerReplicas m_replicas;                                                  // client
    CarReplicas m_no_cars;
    std::map<core::NetId, core::DennisGait> m_gaits; // client
    std::vector<Hit> m_hits;                         // client, to send
    std::map<core::NetId, double> m_last_hit;        // client
    core::DennisLines m_lines;                       // client
    core::Every m_scan{1.0};
    core::Every m_send{core::k_send_interval};
    core::Every m_sweep{5.0};
    core::Every m_bomb{core::k_dennis_bomb_check};
    double m_now{};
    std::uint32_t m_seq{};
    int m_removed_own{};
    bool m_show{};
    bool m_anim_warned{};
    bool m_spawning{}; // client, while replicas spawn
    bool m_voicing{};  // client, while a host line plays on a replica
};

} // namespace gsscoop::game
