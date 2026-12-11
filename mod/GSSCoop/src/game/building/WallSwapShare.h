#pragma once
// Walls changed with the hammer (docs/systems/building.md, "Implemented: walls changed with the hammer").
// The hammer runs natively in each player's own game, so a change is seen as a new part in a wall's place.
// The host broadcasts its own changes; a client reports its own as an action and the host makes the same
// change. A client then puts the host's part in any place where it differs. Game thread only.
#include "core/Every.h"
#include "core/protocol/WallMessages.h"
#include "core/session/Actions.h"
#include "core/sync/WallSwapSync.h"
#include "game/SyncSystem.h"
#include "WallParts.h"

#include <cstddef>
#include <map>
#include <set>
#include <span>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace gsscoop::game
{

class PlayerActions;

class WallSwapShare final : public SyncSystem
{
  public:
    explicit WallSwapShare(PlayerActions& actions) : m_actions(actions) {}

    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;

    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn, double now) override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    std::string dump() const override;

  private:
    static constexpr double k_scan_interval = 0.5;

    struct Incoming
    {
        core::PlayerId from{};
        core::WallLook look;
    };

    bool host() const { return m_role == core::Role::Host; }
    void log_first(const std::vector<core::WallSeen>& seen);
    void report(SyncContext& ctx, const std::vector<core::WallSeen>& changes);
    void take_incoming(SyncContext& ctx, const std::vector<core::WallSeen>& seen,
                       const std::set<std::string>& busy);                                        // host
    void follow_host(const std::vector<core::WallSeen>& seen, const std::set<std::string>& busy); // client
    bool replace(const core::WallSeen& at, const core::WallLook& look);

    core::ActionReply on_swap(core::PlayerId from, std::span<const std::uint8_t> args); // host
    void on_state(const core::WallSwapMsg& msg);                                        // client

    PlayerActions& m_actions;
    WallParts m_parts;
    core::WallSwapSync m_sync;
    RC::Unreal::FWeakObjectPtr m_pawn;
    double m_now{};
    core::Every m_scan{k_scan_interval};
    std::map<std::string, Incoming> m_incoming;
    bool m_reported{};
    std::size_t m_sent{};
    std::size_t m_made{};
    std::size_t m_failed{};
};

} // namespace gsscoop::game
