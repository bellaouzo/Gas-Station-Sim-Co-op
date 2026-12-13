#pragma once
// Register wear (docs/systems/maintenance.md, "Implemented: register wear"). The host owns every
// register's durability. A client's checkouts and sponge run in its own game; it reports the change as
// a delta and copies the host's value once it stops changing its own. Game thread only.
#include "core/Every.h"
#include "core/protocol/RegisterMessages.h"
#include "core/sync/RegisterWearSync.h"
#include "core/sync/StreamSettle.h"
#include "game/SyncSystem.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>

namespace gsscoop::game
{

class RegisterWearShare final : public SyncSystem
{
  public:
    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    std::string dump() const override;

  private:
    // Also the rate limit: the sponge changes the durability every frame, sent at most 5 times a second,
    // unreliable while it goes on and once more when it stops.
    static constexpr double k_poll_interval = 0.2;
    // A client keeps its own value this long after its game last changed it.
    static constexpr double k_hold = 1.0;

    void host_tick(SyncContext& ctx);
    void client_tick(SyncContext& ctx);
    void apply(RC::Unreal::UObject* station, core::NetId id, const core::RegisterWear& wear,
               const core::RegisterLook& look, const std::string& why);
    core::RegisterLook look_of(RC::Unreal::UObject* station, core::NetId id);
    void on_worn(SyncContext& ctx, core::PlayerId from, const core::RegisterWornMsg& msg); // host
    void on_wear(const core::RegisterWearMsg& msg);                                        // client

    core::RegisterWearSync m_sync;
    core::StreamSet<core::NetId> m_streams; // host
    core::SeqGate<core::NetId> m_newest;    // client
    std::uint32_t m_seq{};                  // host; never reset, the clients keep the last number they saw
    core::Every m_poll{k_poll_interval};
    bool m_applying{};
    std::set<bool> m_seen_effect;        // DirtyEffect values the game's own calls used, logged once each
    std::set<core::NetId> m_announced;   // registers logged once with their first value
    std::set<core::NetId> m_dirt_logged; // registers whose first applied dirt values were logged
    std::set<std::pair<core::PlayerId, core::NetId>> m_reporters; // host: logged once per player and register
    std::set<core::NetId> m_looks_logged;                         // registers whose dirt overrides were logged
    std::map<core::NetId, core::RegisterLook> m_host_look;        // client: the look the host last sent
    std::size_t m_sent{};
    std::size_t m_reports{};
    std::size_t m_applied{};
};

} // namespace gsscoop::game
