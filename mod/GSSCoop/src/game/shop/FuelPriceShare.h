#pragma once
// Fuel prices (docs/systems/fuel.md, "Implemented: fuel price"). A client's Set price or Reset on a price
// board asks the host, whose own board applies it, so only the host's pumps close and reopen. Every
// machine also redraws its boards whenever they show something other than the price the game charges: the
// host's price reaches clients as a copied value and a repeated call, and neither redraws the signs.
// Game thread only.
#include "core/Every.h"
#include "core/session/Actions.h"
#include "game/mirror/MirrorTargets.h"
#include "game/SyncSystem.h"

#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

class HookRegistry;
class PlayerActions;

class FuelPriceShare final : public SyncSystem
{
  public:
    struct Request
    {
        core::Bytes args;
        std::string what; // for the log
    };

    explicit FuelPriceShare(PlayerActions& actions) : m_actions(actions) {}

    void install(HookRegistry& hooks) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;

  private:
    // host
    core::ActionReply on_request(core::PlayerId from, std::span<const std::uint8_t> args);
    // client: the host didn't apply this player's change, so the boards go back to the real price
    void on_refused() { m_redraw = true; }
    void send_requests(SyncContext& ctx);
    bool blocks(RC::Unreal::UObject* widget, bool reset);
    void redraw_boards();
    float sell_price(std::uint8_t fuel_type);

    PlayerActions& m_actions;
    bool m_redraw{};
    double m_now{};
    core::Every m_poll{1.0};
    SingletonCache m_singletons;
    std::vector<Request> m_requests;
    std::map<std::string, float> m_drawn; // board name: the price last drawn on its sign
};

// The price per litre customers pay now, from the TrafficManagerSubsystem; 0 if it can't be read.
float fuel_sell_price(RC::Unreal::UObject* traffic, std::uint8_t fuel_type);

} // namespace gsscoop::game
