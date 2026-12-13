#pragma once
// Delivery pallets in other players' hands (docs/systems/orders.md). Each machine reports whether its player
// carries one (HandleActor is a LiftBox_C) and where it sits; the others show a mesh-only copy in front of
// that player's puppet. A real LiftBox_C would trace for racks and take input there. Game thread only.
#include "core/protocol/DeliveryMessages.h"
#include "core/sync/DeliverySync.h"
#include "game/SyncSystem.h"

#include <map>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>

namespace RC::Unreal
{
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

class PuppetManager;

class PalletCarry final : public SyncSystem
{
  public:
    explicit PalletCarry(const PuppetManager& puppets) : m_puppets(puppets) {}

    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* local_pawn, double now) override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    void on_left(SyncContext& ctx, core::PlayerId id) override;

  private:
    struct Copy
    {
        core::PalletCarryMsg state;
        RC::Unreal::FWeakObjectPtr actor;
        RC::Unreal::FWeakObjectPtr puppet; // the one it is attached to
        bool placed{};                     // the state's offset is applied
        bool failed{};                     // no copy for this mesh; not tried again
    };

    void on_carry(SyncContext& ctx, core::PlayerId from, const core::PalletCarryMsg& msg);
    void send_local(SyncContext& ctx);
    void read_local(RC::Unreal::UObject* pawn);
    void show(RC::Unreal::UWorld* world, core::PlayerId id, Copy& copy);
    void remove(core::PlayerId id);

    const PuppetManager& m_puppets;
    core::CarryReporter m_reporter;
    core::CarryBoard m_board;                // host
    core::StreamSet<core::PlayerId> m_relay; // host: what it passed on for each player
    core::SeqGate<core::PlayerId> m_newest;
    core::PalletCarryMsg m_local;
    RC::Unreal::FWeakObjectPtr m_local_pallet;
    bool m_logged_carrying{};
    std::map<core::PlayerId, Copy> m_copies;
};

} // namespace gsscoop::game
