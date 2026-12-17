#include "PaintingOrders.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/Notices.h"
#include "game/PlayerActions.h"
#include "game/shop/delivery/ComingVehicles.h"
#include "game/shop/delivery/DeliveryShare.h"

#include <format>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "painting";
constexpr const char* k_order = "/Script/GSS2.PC_PaintingTab:TryOrderPainting";
constexpr const char* k_truck_path =
    "/Game/DLC001_Customization/Blueprints/RepaintService/RepaintTruck_BP.RepaintTruck_BP_C";
const std::wstring k_truck = L"RepaintTruck_BP_C";
// The game's order loads the truck's class before it charges and queues it.
constexpr double k_watch_window = 30.0;
// EEconomyDetailedYieldType::SERVICES and EEconomyGeneralYieldType::NOT_RELEVANT, as
// UPC_PaintingTab::OrderPainting passes them to AddMoney.
constexpr std::uint8_t k_yield_services = 6;
constexpr std::uint8_t k_general_not_relevant = 2;

const Prop<float> k_cost{L"RepaintCost"};
const Prop<UObject*> k_central_shop{L"CentralShop"};
const Prop<std::int32_t> k_level{L"CurrentActorLevel"};
const LayoutTable k_layout{"painting service",
                           {{L"/Script/GSS2.PC_PaintingTab", {&k_cost}},
                            {L"/Script/GSS2.GSSGameState", {&k_central_shop}},
                            {L"/Script/GSS2.InteractableActor", {&k_level}}}};

bool truck_out()
{
    std::vector<UObject*> found;
    find_all_of(k_truck.c_str(), found);
    for (UObject* obj : found)
    {
        if (live_actor(obj))
        {
            return true;
        }
    }
    return false;
}

RawArray* queue_of(UObject* game_state)
{
    return coming_vehicles(field_object(game_state, STR("AIManager")));
}

std::int32_t station_level(UObject* game_state)
{
    UObject* shop = k_central_shop.object(game_state);
    return shop ? k_level.get(shop).value_or(0) : 0;
}

} // namespace

void PaintingOrders::install(HookRegistry& hooks)
{
    // The PC's button calls it through ProcessEvent, so a client's click can be skipped.
    hooks.block(k_order, k_system, [this](HookCall& call) { return on_click(call); });
    // A gamepad's order is called from the widget's Blueprint and runs here anyway.
    hooks.post(k_order, k_system, [this](HookCall&) { on_local_order(); });
    m_actions.handle(core::k_action_order_painting,
                     [this](core::PlayerId from, core::NetId, auto args) { return on_request(from, args); });
}

void PaintingOrders::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_now = ctx.now;
    m_running = check_layout(k_system, k_layout);
}

void PaintingOrders::stop()
{
    m_running = false;
    m_ask.done();
    m_check.reset();
    m_watch_until = 0.0;
    m_want = false;
    m_paid = false;
    m_orders = 0;
}

std::string PaintingOrders::dump() const
{
    return m_orders ? std::format("{} painting order(s) from clients made here", m_orders) : std::string();
}

void PaintingOrders::tick(SyncContext& ctx)
{
    m_now = ctx.now;
    if (!m_running || m_role != core::Role::Client)
    {
        return;
    }
    if (m_watch_until > 0.0 && !m_check.waiting(ctx.now))
    {
        m_check.wait(ctx.now);
        if (take_local_truck())
        {
            m_paid = true;
            m_watch_until = 0.0;
        }
        else if (ctx.now >= m_watch_until)
        {
            m_watch_until = 0.0;
        }
    }
    if (m_paid)
    {
        send(ctx, true);
    }
    else if (m_want)
    {
        send(ctx, false);
    }
}

bool PaintingOrders::on_click(HookCall& call)
{
    if (!m_running || m_role != core::Role::Client)
    {
        return false;
    }
    if (m_delivery.showing_coming(core::k_coming_painting))
    {
        log_info(k_system, "the host's painters are on their way, as this PC shows; the game refuses this order "
                           "itself");
        return false;
    }
    const auto cost = k_cost.get(call.self());
    const auto money = m_wallet.read(m_now);
    if (cost && money && *money < *cost)
    {
        // The game's own order refuses it with its message and charges nothing.
        return false;
    }
    m_want = true;
    return true;
}

void PaintingOrders::on_local_order()
{
    if (!m_running || m_role != core::Role::Client)
    {
        return;
    }
    log_info(k_system, "this game ran its own painting order (gamepad, or one it refuses); watching for its own "
                       "truck");
    m_watch_until = m_now + k_watch_window;
}

// The game's order charges the wallet and then queues the truck in the same call, so a truck in this
// game's queue means it was paid here. No truck spawns on a client; the host's comes. The entry that
// shows the host's painters on this PC is not ours to take.
bool PaintingOrders::take_local_truck()
{
    UObject* gs = first_live_of(L"GSSGameState");
    RawArray* queue = gs ? queue_of(gs) : nullptr;
    const std::int32_t shown = m_delivery.showing_coming(core::k_coming_painting) ? 1 : 0;
    if (!queue || count_coming(*queue, k_truck) <= shown)
    {
        return false;
    }
    remove_coming(*queue, find_coming(*queue, k_truck));
    log_info(k_system, "took this game's own painters' truck out of ComingVehicles; its payment already went to "
                       "the host, which orders the real one");
    return true;
}

void PaintingOrders::send(SyncContext& ctx, bool paid)
{
    if (!m_ask.ask(ctx.now))
    {
        if (!paid)
        {
            m_want = false;
            log_info(k_system, "a painting order is still waiting for the host; this click is skipped");
        }
        return;
    }
    (paid ? m_paid : m_want) = false;
    log_info(k_system, std::format("asked the host to order the painters ({})", paid ? "paid here" : "the host pays"));
    m_actions.request(ctx, core::k_action_order_painting, core::k_no_entity, core::encode_painting_args(paid),
                      [this](const core::ActionOutcome& outcome) {
                          m_ask.done();
                          if (outcome.status == core::ActionStatus::Accepted)
                          {
                              log_info(k_system, "the host ordered the painters");
                              m_notices.add("The painters are on their way");
                              return;
                          }
                          const core::PaintingCheck why = core::decode_painting_refusal(outcome.data);
                          log_info(k_system, std::format("the host didn't order the painters: {}",
                                                         why == core::PaintingCheck::Ok
                                                             ? std::string("no answer")
                                                             : std::string(core::painting_check_text(why))));
                          const char* text = "The host couldn't order the painters";
                          if (why == core::PaintingCheck::Queued || why == core::PaintingCheck::OnRoad)
                          {
                              text = "The painters are already on their way";
                          }
                          else if (why == core::PaintingCheck::NoMoney)
                          {
                              text = "Not enough money for the painters";
                          }
                          m_notices.add(text, core::ToastKind::Warning);
                      });
}

bool PaintingOrders::charge(float cost)
{
    FunctionCall call(m_wallet.player_state(m_now), STR("AddMoney"));
    return call.set<std::uint8_t>("DetailedYieldType", k_yield_services) && call.set<float>("Quantity", 1.f) &&
           call.set<float>("money", -cost) && call.set<bool>("bTrackEconomy", true) &&
           call.set<std::uint8_t>("MoneyType", 0) &&
           call.set<std::uint8_t>("ForcedYieldType", k_general_not_relevant) && call.invoke();
}

core::ActionReply PaintingOrders::on_request(core::PlayerId from, std::span<const std::uint8_t> args)
{
    const auto paid = core::decode_painting_args(args);
    if (!paid)
    {
        return {core::ActionStatus::BadArgs, {}, std::nullopt};
    }
    UObject* gs = m_running && m_role == core::Role::Host ? first_live_of(L"GSSGameState") : nullptr;
    RawArray* queue = gs ? queue_of(gs) : nullptr;
    UClass* cls = queue ? m_loader.load_class(k_truck_path) : nullptr;
    const float cost = gs ? core::repaint_cost(station_level(gs)) : 0.f;
    const auto money = m_wallet.read(m_now);
    core::PaintingCheck check = core::PaintingCheck::Failed;
    if (cls && (money || *paid))
    {
        check = core::check_painting_order(find_coming(*queue, k_truck) >= 0, truck_out(), money.value_or(0.f), cost,
                                           *paid);
    }
    const bool charged = check == core::PaintingCheck::Ok && !*paid;
    if (charged && !charge(cost))
    {
        check = core::PaintingCheck::Failed;
    }
    if (check == core::PaintingCheck::Ok && !append_coming(*queue, cls))
    {
        check = core::PaintingCheck::Failed;
        if (charged)
        {
            m_wallet.add(cost, m_now);
        }
    }
    if (check != core::PaintingCheck::Ok)
    {
        // The client's own game took the money, and that change already reached this wallet.
        if (*paid)
        {
            m_wallet.add(cost, m_now);
        }
        log_info(k_system,
                 std::format("player {} ordered the painters; refused: {}{}", from, core::painting_check_text(check),
                             *paid ? std::format(", gave back the ${:.0f} it paid", cost) : ""));
        return {core::ActionStatus::Denied, core::encode_painting_refusal(check), std::nullopt};
    }
    ++m_orders;
    log_info(k_system, std::format("player {} ordered the painters for ${:.0f} ({}): queued here (ComingVehicles: {})",
                                   from, cost, *paid ? "paid in its game" : "paid here",
                                   coming_vehicles_text(field_object(gs, STR("AIManager")))));
    return {};
}

} // namespace gsscoop::game
