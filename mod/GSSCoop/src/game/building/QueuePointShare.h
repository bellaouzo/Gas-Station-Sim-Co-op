#pragma once
// Register queue points placed with the hammer (docs/systems/building.md, "Implemented: roofs, floors and
// queue points"). Each register's arrows are read once no hammer here has its queue open. The host
// broadcasts its own changes; a client reports its own as an action and the host makes the same change.
// A client then follows the host's queues. Game thread only.
#include "core/Every.h"
#include "core/protocol/HammerMessages.h"
#include "core/session/Actions.h"
#include "core/sync/HammerEditSync.h"
#include "game/SyncSystem.h"

#include <cstddef>
#include <map>
#include <span>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace gsscoop::game
{

class PlayerActions;

class QueuePointShare final : public SyncSystem
{
  public:
    explicit QueuePointShare(PlayerActions& actions) : m_actions(actions) {}

    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;

    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn, double now) override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    std::string dump() const override;

  private:
    static constexpr double k_scan_interval = 1.0;

    using Points = std::vector<core::QueuePoint>;

    struct Incoming
    {
        core::PlayerId from{};
        Points points;
    };

    bool host() const { return m_role == core::Role::Host; }
    void report(SyncContext& ctx, core::NetId desk, const Points& points);
    void take_incoming(SyncContext& ctx, core::NetId id, RC::Unreal::UObject* desk, const Points& here); // host
    void follow_host(core::NetId id, RC::Unreal::UObject* desk, const Points& here);                     // client
    bool apply(core::NetId id, RC::Unreal::UObject* desk, const Points& points);

    core::ActionReply on_action(core::PlayerId from, core::NetId desk, std::span<const std::uint8_t> args); // host
    void on_state(const core::QueuePointsMsg& msg);                                                         // client

    PlayerActions& m_actions;
    core::HammerEditSync<core::NetId, Points> m_sync;
    RC::Unreal::FWeakObjectPtr m_open;   // the register whose queue the local hammer has open
    RC::Unreal::FWeakObjectPtr m_closed; // the one it had open last, until a scan has read it
    double m_closed_at{};
    double m_now{};
    core::Every m_scan{k_scan_interval};
    std::map<core::NetId, Incoming> m_incoming;
    std::size_t m_sent{};
    std::size_t m_made{};
    std::size_t m_failed{};
};

} // namespace gsscoop::game
