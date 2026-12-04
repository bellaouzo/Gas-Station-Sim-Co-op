#pragma once
// The fuel tank valve (docs/systems/fuel.md). The tanker's driver waits on the host for the host's valve,
// so a client's turn of the wheel is made on the host's wheel instead. Game thread only.
#include "core/session/Actions.h"
#include "game/SyncSystem.h"

#include <optional>
#include <span>
#include <Unreal/FWeakObjectPtr.hpp>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class PlayerActions;

class FuelValve final : public SyncSystem
{
  public:
    explicit FuelValve(PlayerActions& actions) : m_actions(actions) {}

    void install(HookRegistry& hooks) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;

  private:
    bool blocks(RC::Unreal::UObject* wheel);                                               // client
    core::ActionReply on_request(core::PlayerId from, std::span<const std::uint8_t> args); // host
    void on_outcome(const core::ActionOutcome& outcome);                                   // client

    PlayerActions& m_actions;
    bool m_suppressed{};
    std::optional<core::Vec3> m_pending;
    RC::Unreal::FWeakObjectPtr m_wheel; // client: the wheel that was clicked, turned once the host did
};

} // namespace gsscoop::game
