#pragma once
// The loan biker (docs/systems/money.md, "Bank loans"). The host's DE_LoanBiker_C takes the money and the
// debt; clients play the same scene, starting when the host's does, with its payment and forgiveness
// skipped, and never let a biker of their own come. Game thread only.
#include "core/sync/LoanBikerSync.h"
#include "game/engine/CachedObject.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/SyncSystem.h"
#include "Wallet.h"

#include <cstddef>
#include <optional>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace gsscoop::game
{

class HookCall;

class LoanBikerShare final : public SyncSystem
{
  public:
    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* local_pawn, double now) override;
    void tick(SyncContext& ctx) override;
    std::string dump() const override;

  private:
    bool client() const { return m_running && m_role == core::Role::Client; }
    bool host() const { return m_running && m_role == core::Role::Host; }
    // host
    void host_started();
    void host_ran(bool after);
    // client
    void on_biker(const core::LoanBikerMsg& msg, double now);
    void client_init(RC::Unreal::UObject* biker);
    void on_credits(HookCall& call);
    bool block_pay(HookCall& call);
    void add_biker();
    void end_scene();

    Wallet m_wallet;
    SingletonCache m_singletons;
    ReplicaSpawner m_classes;
    core::BikerHost m_host;
    core::BikerScene m_scene;
    RC::Unreal::FWeakObjectPtr m_ours; // client: the biker playing the host's scene
    std::vector<core::LoanBikerMsg> m_outgoing;
    std::optional<float> m_money_before; // host: around one run of its biker's graph
    std::size_t m_played{};
    double m_now{};
};

} // namespace gsscoop::game
