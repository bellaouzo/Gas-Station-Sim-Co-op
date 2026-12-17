#pragma once
// The gas station roof and floors changed with the hammer (docs/systems/building.md, "Implemented: roofs,
// floors and queue points"). The hammer runs natively in each player's game. The host broadcasts its own
// changes; a client reports its own as an action and the host makes the same change. A client then follows
// the host's roof and floors. Game thread only.
#include "core/Every.h"
#include "core/protocol/MessageRef.h"
#include "core/session/Actions.h"
#include "core/sync/HammerEditSync.h"
#include "game/SyncSystem.h"
#include "HammerEdits.h"

#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>

namespace gsscoop::game
{

class PlayerActions;

class RoofFloorShare final : public SyncSystem
{
  public:
    explicit RoofFloorShare(PlayerActions& actions) : m_actions(actions) {}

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
        std::string value;
    };

    bool host() const { return m_role == core::Role::Host; }
    void set_busy(const std::string& key, bool busy, double now);
    std::optional<std::string> read(const std::string& key, double now);
    bool apply(const std::string& key, const std::string& value, double now);
    static void send(const std::string& key, const std::string& value,
                     const std::function<void(core::MessageRef)>& out);
    void report(SyncContext& ctx, const std::string& key, const std::string& value);
    void take_incoming(SyncContext& ctx, const std::string& key, const std::string& here); // host
    void follow_host(const std::string& key, const std::string& here);                     // client

    core::ActionReply on_action(core::PlayerId from, const std::string& key, std::optional<std::string> value);
    void on_state(const std::string& key, const std::string& value); // client

    PlayerActions& m_actions;
    HammerEdits m_edits;
    core::HammerEditSync<std::string, std::string> m_sync;
    std::set<std::string> m_busy;
    double m_now{};
    core::Every m_scan{k_scan_interval};
    std::map<std::string, Incoming> m_incoming;
    std::size_t m_sent{};
    std::size_t m_made{};
    std::size_t m_failed{};
};

} // namespace gsscoop::game
