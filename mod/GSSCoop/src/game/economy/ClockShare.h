#pragma once
#include "core/sync/ClockSync.h"
#include "game/SyncSystem.h"

#include <Unreal/FWeakObjectPtr.hpp>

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
    void tick(SyncContext& ctx) override;                        // host
    void on_join(SyncContext& ctx, core::PlayerId id) override;  // host

  private:
    void on_sync(const core::TimeSyncMsg& host, double now);  // client
    std::optional<core::TimeSyncMsg> read(double now);
    void write(const core::TimeSyncMsg& t);
    RC::Unreal::UObject* find(RC::Unreal::FWeakObjectPtr& cache, const wchar_t* class_name, double now);

    core::ClockSync m_sync;
    bool m_first_sync{true};
    RC::Unreal::FWeakObjectPtr m_game_state;
    RC::Unreal::FWeakObjectPtr m_sky;
    double m_next_search{};
};

} // namespace gsscoop::game
