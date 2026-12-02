#pragma once
#include "core/sync/ClockSync.h"
#include "core/session/Session.h"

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
class ClockShare
{
  public:
    void start(core::Role role);
    void stop();

    void tick(core::Session& session, double now);                         // host
    void on_join(core::Session& session, core::PlayerId id, double now);   // host
    void on_sync(const core::TimeSyncMsg& host, double now);               // client

  private:
    std::optional<core::TimeSyncMsg> read(double now);
    void write(const core::TimeSyncMsg& t);
    RC::Unreal::UObject* find(RC::Unreal::FWeakObjectPtr& cache, const wchar_t* class_name, double now);

    core::ClockSync m_sync;
    core::Role m_role{core::Role::Host};
    bool m_running{};
    bool m_first_sync{true};
    RC::Unreal::FWeakObjectPtr m_game_state;
    RC::Unreal::FWeakObjectPtr m_sky;
    double m_next_search{};
};

} // namespace gsscoop::game
