#include "FuelPriceShare.h"

#include "core/protocol/ActionMessages.h"
#include "core/sync/FuelPriceSync.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/PlayerActions.h"

#include <cmath>
#include <format>
#include <string>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "fuel";
constexpr float k_same_price = 0.001f;
constexpr const char* k_apply_path =
    "/Game/Blueprints/TrafficSystem/WBP_FuelPriceBoardWidget.WBP_FuelPriceBoardWidget_C:ApplyPrice";
constexpr const char* k_reset_path =
    "/Game/Blueprints/TrafficSystem/WBP_FuelPriceBoardWidget.WBP_FuelPriceBoardWidget_C:ResetPrice";
constexpr const wchar_t* k_widget_class = STR("WBP_FuelPriceBoardWidget_C");

// AFuelPriceBoard
const Prop<std::uint8_t> k_board_fuel{L"FuelType"};
const Prop<float> k_board_price{L"CurrentDisplayPrice"};
const Prop<bool> k_board_editing{L"bMinigameActive"};
// its WBP_FuelPriceBoardWidget_C sign
const Prop<std::uint8_t> k_sign_fuel{L"Fuel Type"};
const Prop<float> k_sign_price{L"FuelSellPrice"};

std::vector<UObject*> live_boards()
{
    std::vector<UObject*> found;
    find_all_of(STR("FuelPriceBoard"), found);
    std::erase_if(found, [](UObject* obj) { return !live_actor(obj); });
    return found;
}

// The board's sign: the widget that shows its price and runs Set price and Reset.
UObject* sign_of(UObject* board)
{
    UObject* widget = field_object(board, STR("PriceBoardWidgetRef"));
    return widget && is_a(widget, k_widget_class) ? widget : nullptr;
}

std::string price_text(float price)
{
    return std::format("{:.2f}", price);
}

} // namespace

void FuelPriceShare::install(HookRegistry& hooks)
{
    hooks.block(k_apply_path, k_system, [this](HookCall& call) { return blocks(call.self(), false); });
    hooks.block(k_reset_path, k_system, [this](HookCall& call) { return blocks(call.self(), true); });
    m_actions.handle(core::k_action_fuel_price,
                     [this](core::PlayerId from, core::NetId, auto args) { return on_request(from, args); });
}

void FuelPriceShare::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_running = true;
}

void FuelPriceShare::stop()
{
    m_running = false;
    m_redraw = false;
    m_poll.reset();
    m_singletons.clear();
    m_requests.clear();
    m_drawn.clear();
}

// A client's board would close and reopen its own pumps, which sends the host's customers home here.
bool FuelPriceShare::blocks(UObject* widget, bool reset)
{
    if (!m_running || m_role != core::Role::Client || !widget)
    {
        return false;
    }
    const auto price = k_sign_price.get(widget);
    core::FuelPriceArgs args{k_sign_fuel.get(widget).value_or(0), reset, price && !reset ? *price : 0.f};
    const std::string what = reset ? "the default fuel price" : "fuel price " + price_text(args.price);
    if (!reset && !core::decode_fuel_price(core::encode_fuel_price(args)))
    {
        log_warn(k_system, std::format("the board gave an unusable price ({}); nothing was sent", args.price));
        m_redraw = true;
        return true;
    }
    m_requests.push_back(Request{core::encode_fuel_price(args), what});
    log_info(k_system, std::format("asked the host to set {}", what));
    return true;
}

core::ActionReply FuelPriceShare::on_request(core::PlayerId from, std::span<const std::uint8_t> data)
{
    const auto args = core::decode_fuel_price(data);
    if (!args)
    {
        return {core::ActionStatus::BadArgs, {}, std::nullopt};
    }
    if (!m_running || m_role != core::Role::Host)
    {
        return {core::ActionStatus::Denied, {}, std::nullopt};
    }
    // The host's own sign does what its Set price or Reset button would: close and reopen the pumps, set
    // the price (which call forwarding repeats on the clients) and redraw itself.
    for (UObject* board : live_boards())
    {
        const auto type = k_board_fuel.get(board);
        UObject* sign = sign_of(board);
        if (!type || *type != args->fuel_type || !sign)
        {
            continue;
        }
        bool ok = true;
        if (!args->reset)
        {
            ok = k_sign_price.set(sign, args->price);
        }
        FunctionCall apply(sign, args->reset ? STR("ResetPrice") : STR("ApplyPrice"));
        ok = ok && apply.invoke();
        const std::string what = args->reset ? "the default fuel price" : "fuel price " + price_text(args->price);
        if (ok)
        {
            m_redraw = true;
            log_info(k_system, std::format("player {} set {}; it is {} now", from, what,
                                           price_text(sell_price(args->fuel_type))));
            return {};
        }
        log_warn(k_system, std::format("player {} asked for {}, but the board could not apply it", from, what));
        return {core::ActionStatus::Denied, {}, std::nullopt};
    }
    log_warn(k_system, std::format("player {} changed the fuel price, but this world has no price board for fuel "
                                   "type {}; ignored",
                                   from, args->fuel_type));
    return {core::ActionStatus::Denied, {}, std::nullopt};
}

void FuelPriceShare::tick(SyncContext& ctx)
{
    const double now = ctx.now;
    m_now = now;
    if (m_running && (!m_poll.waiting(now) || m_redraw))
    {
        m_poll.wait(now);
        redraw_boards();
        m_redraw = false;
    }
    send_requests(ctx);
}

void FuelPriceShare::send_requests(SyncContext& ctx)
{
    for (auto& r : std::exchange(m_requests, {}))
    {
        auto done = [this, what = r.what](const core::ActionOutcome& outcome) {
            if (outcome.status == core::ActionStatus::Accepted)
            {
                log_info(k_system, std::format("the host set {}", what));
                return;
            }
            log_warn(k_system, std::format("the host did not set {} (status {}); see the host's log", what,
                                           static_cast<int>(outcome.status)));
            on_refused();
        };
        m_actions.request(ctx, core::k_action_fuel_price, core::k_no_entity, std::move(r.args), std::move(done));
    }
}

float FuelPriceShare::sell_price(std::uint8_t fuel_type)
{
    return fuel_sell_price(m_singletons.find(L"TrafficManagerSubsystem", m_now), fuel_type);
}

float fuel_sell_price(UObject* traffic, std::uint8_t fuel_type)
{
    FunctionCall get(traffic, STR("GetFuelSellPrice"));
    if (!traffic || !get.set<std::uint8_t>("FuelType", fuel_type) || !get.invoke())
    {
        return 0.f;
    }
    return get.get<float>("ReturnValue").value_or(0.f);
}

// A board shows CurrentDisplayPrice on its sign. Each board is redrawn whenever the price differs from the
// one last drawn there, since the sign's digits can be stale while that field is already right. Left alone
// while someone here is editing it.
void FuelPriceShare::redraw_boards()
{
    for (UObject* board : live_boards())
    {
        const auto type = k_board_fuel.get(board);
        float* shown = k_board_price.ptr(board);
        if (!type || !shown || k_board_editing.get(board).value_or(false))
        {
            continue;
        }
        const float price = sell_price(*type);
        const std::string name = narrow(board->GetName());
        const auto drawn = m_drawn.find(name);
        const bool stale = drawn == m_drawn.end() || std::fabs(drawn->second - price) >= k_same_price ||
                           std::fabs(*shown - price) >= k_same_price;
        if (price <= 0.f || (!stale && !m_redraw))
        {
            continue;
        }
        const float before = *shown;
        *shown = price;
        m_drawn[name] = price;
        if (UObject* sign = sign_of(board))
        {
            k_sign_price.set(sign, price);
            FunctionCall digits(sign, STR("SetFuelPriceFromFloat"));
            if (digits.set<float>("FuelPrice", price) && digits.set<bool>("DoAnimation", false))
            {
                digits.invoke();
            }
            FunctionCall active(sign, STR("UpdateActivePrice"));
            active.invoke();
        }
        if (std::fabs(before - price) >= k_same_price)
        {
            log_info(k_system, std::format("{} showed {}; redrawn with the price in use, {}", name, price_text(before),
                                           price_text(price)));
        }
    }
}

} // namespace gsscoop::game
