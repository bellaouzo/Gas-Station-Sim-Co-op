#pragma once
#include "core/Every.h"
#include "core/protocol/ClockMessages.h"
#include "core/sync/ClockSync.h"
#include "game/engine/CachedObject.h"
#include "game/SyncSystem.h"

#include <cstdint>
#include <optional>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

// The host's game clock drives the session (docs/systems/time.md). Both clocks run at the same rate,
// so clients only snap to the host when they drift, for example after the host sat in the pause menu.
class ClockShare final : public SyncSystem
{
  public:
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;                       // host
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host

    // the game clock in minutes, or nullopt while it can't be read
    std::optional<std::int64_t> total_minutes(double now);

  private:
    void on_sync(const core::TimeSyncMsg& host, double now); // client
    std::optional<core::TimeSyncMsg> read(double now);
    void write(const core::TimeSyncMsg& t);

    core::ClockSync m_sync;
    bool m_first_sync{true};
    core::Every m_poll{0.25}; // a game minute lasts longer
    SingletonCache m_objects;
};

} // namespace gsscoop::game
