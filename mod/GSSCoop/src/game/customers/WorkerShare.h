#pragma once
// Host: announces every worker pawn (Employee_Base_C) and streams its pose. Client: pairs each host worker
// with the copy its own save put in the world, or shows a replica, and moves and animates it from the host's
// data (docs/systems/workers.md). Game thread only.
#include "core/Every.h"
#include "core/protocol/WorkerMessages.h"
#include "core/sync/ItemMotion.h"
#include "core/sync/WorkerRoster.h"
#include "core/Version.h"
#include "game/customers/replicas/CarReplicas.h"
#include "game/customers/replicas/WalkerReplicas.h"
#include "game/mirror/WorkerLookup.h"
#include "game/SyncSystem.h"

#include <functional>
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

class EntityRegistry;
class HookRegistry;

class WorkerShare final : public SyncSystem, public WorkerLookup
{
  public:
    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    // client: pair, spawn and move the replicas
    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn, double now) override;
    void dump_state(std::vector<std::string>& out, double now) const override;

    // Host: the id of a worker pawn, so its animations go out under it; k_no_entity for anything else.
    core::NetId worker_id(core::EntityHandle pawn) const { return m_roster.id_of(pawn); }
    // Either side: the id of a worker's pawn (a replica or a paired copy on a client), and the pawn of an id.
    core::NetId id_of_pawn(RC::Unreal::UObject* pawn) const;
    RC::Unreal::UObject* pawn_of(core::NetId id) const;
    // Called with a worker's pawn just before the pawn goes (host's WorkerGone received, client side).
    void before_gone(std::function<void(RC::Unreal::UObject*)> fn) { m_before_gone = std::move(fn); }

    // WorkerLookup: the host's live pawns, or on a client the paired copies and replicas
    std::vector<std::pair<core::NetId, RC::Unreal::UObject*>> workers() const override;
    RC::Unreal::UObject* worker(core::NetId id) const override;

  private:
    void scan(SyncContext& ctx);
    void drop_dead(SyncContext& ctx);
    void send_poses(SyncContext& ctx, double now);
    core::WorkerSpawnMsg describe(RC::Unreal::UObject* pawn) const;
    void on_spawn(const core::WorkerSpawnMsg& spawn, double now);
    void on_gone(core::NetId id);
    void pair_with_copies();

    core::WorkerRoster m_roster;
    std::unordered_map<core::EntityHandle, RC::Unreal::FWeakObjectPtr> m_actors; // host only
    std::map<core::NetId, core::FlagPoseGate> m_sent;                            // host
    WalkerReplicas m_replicas;                                                   // client only
    CarReplicas m_no_cars;                                                       // workers never ride in one
    std::vector<RC::Unreal::FWeakObjectPtr> m_retired; // client: copies of fired workers, kept hidden
    std::function<void(RC::Unreal::UObject*)> m_before_gone;
    // Finding the pawns walks every object in the game. A hire or a fire asks for a scan at once, so the
    // timer only catches what those hooks miss.
    core::Every m_scan{2.0};
    bool m_dead_seen{}; // host: the pose send met a destroyed pawn
    core::Every m_send{core::k_send_interval};
    core::Every m_pair{1.0};
    std::uint32_t m_seq{};
    bool m_show{};
    bool m_pair_now{};
    int m_paired{};
    int m_spawned{};
};

} // namespace gsscoop::game
