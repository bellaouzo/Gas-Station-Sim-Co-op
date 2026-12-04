#pragma once
// Fuel prices (docs/systems/fuel.md, "Implemented: fuel price"). A client's Set price or Reset on a price
// board asks the host, whose own board applies it, so only the host's pumps close and reopen. Every
// machine also redraws its boards whenever they show something other than the price the game charges: the
// host's price reaches clients as a copied value and a repeated call, and neither redraws the signs.
// Game thread only.
#include "core/session/Actions.h"
#include "core/session/Session.h"
#include "game/mirror/MirrorTargets.h"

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

class FuelPriceShare
{
  public:
    struct Request
    {
        core::Bytes args;
        std::string what;  // for the log
    };

    void install(HookRegistry& hooks);
    void start(core::Role role);
    void stop();
    void tick(double now);

    // host
    core::ActionReply on_request(core::PlayerId from, std::span<const std::uint8_t> args);
    // client: the host didn't apply this player's change, so the boards go back to the real price
    void on_refused() { m_redraw = true; }
    std::vector<Request> take_requests() { return std::exchange(m_requests, {}); }

  private:
    bool blocks(RC::Unreal::UObject* widget, bool reset);
    void redraw_boards();
    float sell_price(std::uint8_t fuel_type);

    core::Role m_role{core::Role::Host};
    bool m_running{};
    bool m_redraw{};
    double m_now{};
    double m_next_poll{};
    SingletonCache m_singletons;
    std::vector<Request> m_requests;
    std::map<std::string, float> m_drawn;  // board name: the price last drawn on its sign
};

} // namespace gsscoop::game
