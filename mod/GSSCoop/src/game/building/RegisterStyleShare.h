#pragma once
// Register counter models and colours changed in the hammer's cash desk menu (docs/systems/building.md,
// "Implemented: register styles"). Each register is read once a second while this player's menu isn't
// open on it. The host broadcasts its own changes; a client reports its own as an action and the host
// makes the same change. A client then follows the host's styles. Game thread only.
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

namespace gsscoop::game
{

class PlayerActions;

class RegisterStyleShare final : public SyncSystem
{
  public:
    explicit RegisterStyleShare(PlayerActions& actions) : m_actions(actions) {}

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

    struct Incoming
    {
        core::PlayerId from{};
        core::RegisterStyle style;
    };

    bool host() const { return m_role == core::Role::Host; }
    void menu_opened(RC::Unreal::UObject* widget);
    void menu_closed();
    // True while this player's menu has the register open; also marks it touched.
    bool open_here(core::NetId id, RC::Unreal::UObject* desk, double now);
    void report(SyncContext& ctx, core::NetId id, RC::Unreal::UObject* desk, const core::RegisterStyle& style);
    // host
    void take_incoming(SyncContext& ctx, core::NetId id, RC::Unreal::UObject* desk, const core::RegisterStyle& here);
    // client
    void follow_host(core::NetId id, RC::Unreal::UObject* desk, const core::RegisterStyle& here);
    bool apply(core::NetId id, RC::Unreal::UObject* desk, const core::RegisterStyle& style);

    core::ActionReply on_action(core::PlayerId from, core::NetId desk, std::span<const std::uint8_t> args); // host
    void on_state(const core::RegisterStyleMsg& msg);                                                       // client

    PlayerActions& m_actions;
    core::HammerEditSync<core::NetId, core::RegisterStyle> m_sync;
    RC::Unreal::FWeakObjectPtr m_open;   // the register this player's cash desk menu has open
    RC::Unreal::FWeakObjectPtr m_closed; // the one it closed last, until the next scan
    double m_closed_at{};
    double m_frame_now{};
    double m_now{};
    core::Every m_scan{k_scan_interval};
    std::map<core::NetId, Incoming> m_incoming;
    std::size_t m_sent{};
    std::size_t m_made{};
    std::size_t m_failed{};
};

} // namespace gsscoop::game
