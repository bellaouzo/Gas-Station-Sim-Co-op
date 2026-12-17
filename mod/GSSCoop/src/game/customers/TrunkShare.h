#pragma once
// Trunk loot of the host's customer cars and of trunks placed in the level (docs/systems/customers.md,
// "Implemented: trunk loot"). The host sends each trunk and decides who loots it; a client writes it onto its
// copy and asks the host before its player takes the loot. A client's failed or abandoned pick is carried
// out on the host. Game thread only.
#include "core/Every.h"
#include "core/protocol/ActionMessages.h"
#include "core/session/Actions.h"
#include "core/sync/TrunkSync.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/SyncSystem.h"
#include "LevelTrunks.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <utility>
#include <vector>

namespace gsscoop::game
{

class CustomerShare;
class EntityRegistry;
class HookCall;
class Notices;
class PlayerActions;

class TrunkShare final : public SyncSystem
{
  public:
    TrunkShare(PlayerActions& actions, CustomerShare& customers, Notices& notices)
        : m_actions(actions), m_customers(customers), m_notices(notices)
    {
    }

    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    std::string dump() const override;
    // Host: the cards each client was given by a loot since the last call.
    std::vector<std::pair<core::PlayerId, std::vector<core::TrunkItem>>> take_card_grants()
    {
        return std::exchange(m_card_grants, {});
    }

  private:
    static constexpr double k_poll_interval = 0.5;
    // Host: reading a trunk is its lock, its inventory and its cards. One is read a few polls in a row when
    // its car is new, when something is known to have touched it, and in a sweep of them all.
    static constexpr double k_sweep_interval = 5.0;
    static constexpr std::uint8_t k_early_reads = 3;

    struct Reads
    {
        std::uint8_t early{k_early_reads};
        bool touched{};
    };

    // true skips the game's own open
    bool on_open(HookCall& call);
    bool on_failed_pick(RC::Unreal::UObject* trunk); // client
    void on_clean(HookCall& call);                   // client
    void send_fails(SyncContext& ctx);
    void poll_host(SyncContext& ctx);
    void write_replicas(SyncContext& ctx);
    void ask(SyncContext& ctx, core::NetId vehicle);
    void on_answer(core::NetId vehicle, const core::ActionOutcome& outcome);  // client
    void level_answer(core::NetId trunk, const core::ActionOutcome& outcome); // client
    RC::Unreal::UObject* host_trunk(core::NetId vehicle) const;
    RC::Unreal::UObject* replica_trunk(core::NetId vehicle) const;
    core::NetId host_vehicle_of(RC::Unreal::UObject* trunk) const;
    core::NetId replica_vehicle_of(RC::Unreal::UObject* trunk) const;
    // Host: something just changed this trunk, or is about to; it is read on the next tick.
    void touch(core::NetId vehicle);
    bool read_due(core::NetId vehicle);
    // One trunk's contents as a line for the log.
    static std::string describe(const core::TrunkLootMsg& t);

    core::ActionReply on_loot(core::PlayerId from, core::NetId vehicle);     // host
    core::ActionReply on_level_loot(core::PlayerId from, core::NetId trunk); // host
    core::ActionReply on_lock(core::PlayerId from, core::NetId vehicle,
                              std::span<const std::uint8_t> args); // host
    core::ActionReply on_fail(core::PlayerId from, core::NetId vehicle,
                              std::span<const std::uint8_t> args); // host

    PlayerActions& m_actions;
    CustomerShare& m_customers;
    Notices& m_notices;
    core::TrunkHost m_host;
    core::TrunkClient m_client;
    LevelTrunks m_levels;
    EntityRegistry* m_entities{};
    double m_now{};
    ReplicaSpawner m_classes;                                    // client: card classes
    std::map<core::NetId, RC::Unreal::FWeakObjectPtr> m_written; // client: the trunk each state went into
    std::vector<core::NetId> m_to_ask;                           // client: opens skipped since the last tick
    core::TrunkFails m_fails;                                    // client: failed or quit picks not sent yet
    bool m_show{};                                               // client: shows the host's cars
    core::Every m_poll{k_poll_interval};
    core::Every m_sweep{k_sweep_interval}; // host
    std::map<core::NetId, Reads> m_reads;  // host
    std::size_t m_loots{};
    std::vector<std::pair<core::PlayerId, std::vector<core::TrunkItem>>> m_card_grants; // host
};

} // namespace gsscoop::game
