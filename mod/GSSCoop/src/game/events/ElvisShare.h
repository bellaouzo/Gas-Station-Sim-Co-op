#pragma once
// Elvis, the Halloween ghost Event_Elvis_C sends at 22:00 (docs/systems/events.md). Host: announces his
// pawn and streams his pose. Client: its own event is skipped (ClientAuthority), and it shows a replica
// with no AI that fades out when the host's does.
// Game thread only.
#include "core/Every.h"
#include "core/sync/ElvisSync.h"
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
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

class HookCall;

class ElvisShare final : public SyncSystem
{
  public:
    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    // client: spawn, move and fade the replicas
    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn, double now) override;
    void dump_state(std::vector<std::string>& out, double now) const override;

  private:
    bool on_appear(HookCall& call);
    void scan(SyncContext& ctx);
    void drop_dead(SyncContext& ctx);
    void send_poses(SyncContext& ctx, double now);

    void on_spawn(const core::ElvisSpawnMsg& spawn);
    void on_gone(core::NetId id);
    void end_fades(double now);
    void remove_own();

    core::ElvisRoster m_roster;
    std::unordered_map<core::EntityHandle, RC::Unreal::FWeakObjectPtr> m_pawns; // host
    std::map<core::NetId, core::PoseGate> m_sent;                               // host
    std::vector<core::NetId> m_leaving;                                         // host, to send
    WalkerReplicas m_replicas;                                                  // client
    CarReplicas m_no_cars;
    core::ElvisFades m_fades;                                   // client
    std::map<core::NetId, RC::Unreal::FWeakObjectPtr> m_fading; // client
    core::Every m_scan{1.0};
    core::Every m_send{core::k_send_interval};
    core::Every m_sweep{5.0};
    double m_now{};
    std::uint32_t m_seq{};
    int m_removed_own{};
    bool m_show{};
    bool m_host_fade{}; // client, while the mod fades a replica out
};

} // namespace gsscoop::game
