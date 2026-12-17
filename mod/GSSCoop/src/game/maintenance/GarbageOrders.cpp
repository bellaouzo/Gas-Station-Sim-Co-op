#include "GarbageOrders.h"

#include "game/engine/ActorRead.h"
#include "game/engine/Broadcast.h"
#include "game/engine/CachedObject.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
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

constexpr const char* k_system = "garbage";
constexpr const char* k_order = "/Script/GSS2.PC_GarbageDeliveryTab:TryOrderGarbageCollector";
constexpr const char* k_truck_path = "/Game/Blueprints/Vehicles/TrashTruck_BP.TrashTruck_BP_C";
const std::wstring k_truck = L"TrashTruck_BP_C";
// The order loads the truck's class before it queues it.
constexpr double k_drop_window = 30.0;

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

} // namespace

void GarbageOrders::install(HookRegistry& hooks)
{
    // The PC's button calls it through ProcessEvent, so a client's click can be skipped.
    hooks.block(k_order, k_system, [this](HookCall&) { return on_click(); });
    // A gamepad's order is called from the widget's Blueprint and runs here anyway.
    hooks.post(k_order, k_system, [this](HookCall&) { on_local_order(); });
    m_actions.handle(core::k_action_order_garbage,
                     [this](core::PlayerId from, core::NetId, auto args) { return on_request(from, args); });
}

void GarbageOrders::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_now = ctx.now;
    m_running = true;
}

void GarbageOrders::stop()
{
    m_running = false;
    m_ask.done();
    m_check.reset();
    m_drop_until = 0.0;
    m_want = false;
    m_clicked = false;
    m_orders = 0;
    m_achievements.clear();
}

std::string GarbageOrders::dump() const
{
    return m_orders ? std::format("{} garbage truck order(s) from clients made here", m_orders) : std::string();
}

void GarbageOrders::tick(SyncContext& ctx)
{
    m_now = ctx.now;
    if (!m_running || m_role != core::Role::Client)
    {
        return;
    }
    if (m_want)
    {
        send(ctx);
    }
    if (m_drop_until > 0.0 && !m_check.waiting(ctx.now))
    {
        m_check.wait(ctx.now);
        drop_local_truck(ctx.now);
    }
}

bool GarbageOrders::on_click()
{
    if (!m_running || m_role != core::Role::Client)
    {
        return false;
    }
    if (m_delivery.showing_coming(core::k_coming_garbage))
    {
        log_info(k_system, "the host's garbage truck is on its way, as this PC shows; the game refuses this order "
                           "itself");
        return false;
    }
    m_want = true;
    m_clicked = true;
    return true;
}

void GarbageOrders::on_local_order()
{
    if (!m_running || m_role != core::Role::Client)
    {
        return;
    }
    // The PC's entry for the host's truck made the game refuse it, with its own message.
    if (m_delivery.showing_coming(core::k_coming_garbage))
    {
        log_info(k_system, "this game refused its own order, as the host's garbage truck is on its way; the host "
                           "isn't asked");
        return;
    }
    log_info(k_system, "this game ordered a garbage truck itself (gamepad); asking the host for the real one");
    m_want = true;
    m_clicked = false;
    m_drop_until = m_now + k_drop_window;
}

void GarbageOrders::send(SyncContext& ctx)
{
    m_want = false;
    if (!m_ask.ask(ctx.now))
    {
        log_info(k_system, "a garbage truck order is still waiting for the host; this click is skipped");
        return;
    }
    log_info(k_system, "asked the host to order the garbage truck");
    m_actions.request(ctx, core::k_action_order_garbage, core::k_no_entity, {},
                      [this, clicked = m_clicked](const core::ActionOutcome& outcome) { on_answer(outcome, clicked); });
}

void GarbageOrders::on_answer(const core::ActionOutcome& outcome, bool clicked)
{
    m_ask.done();
    if (outcome.status == core::ActionStatus::Accepted)
    {
        log_info(k_system, "the host ordered the garbage truck");
        m_notices.add("The garbage truck is on its way");
        // The game's own order grants it; a gamepad order already ran here and did.
        if (clicked && m_running)
        {
            m_achievements.grant(core::k_trash_order_achievement, "ordering the garbage truck");
        }
        return;
    }
    const core::GarbageCheck why = core::decode_garbage_refusal(outcome.data);
    log_info(k_system, std::format("the host didn't order the garbage truck: {}",
                                   why == core::GarbageCheck::Ok ? std::string("no answer")
                                                                 : std::string(core::garbage_check_text(why))));
    m_notices.add(why == core::GarbageCheck::Queued || why == core::GarbageCheck::OnRoad
                      ? "The garbage truck is already on its way"
                      : "The host couldn't order the garbage truck",
                  core::ToastKind::Warning);
}

// No truck spawns on a client; the host's comes. Left in this game's queue, it would wait there forever.
// The entry that shows the host's truck on this PC is not ours to take.
void GarbageOrders::drop_local_truck(double now)
{
    if (now >= m_drop_until)
    {
        m_drop_until = 0.0;
        return;
    }
    UObject* gs = first_live_of(L"GSSGameState");
    RawArray* queue = gs ? queue_of(gs) : nullptr;
    const std::int32_t shown = m_delivery.showing_coming(core::k_coming_garbage) ? 1 : 0;
    if (!queue || count_coming(*queue, k_truck) <= shown)
    {
        return;
    }
    remove_coming(*queue, find_coming(*queue, k_truck));
    m_drop_until = 0.0;
    log_info(k_system, "took this game's own garbage truck out of ComingVehicles; the host's comes instead");
}

core::ActionReply GarbageOrders::on_request(core::PlayerId from, std::span<const std::uint8_t> args)
{
    if (!args.empty())
    {
        return {core::ActionStatus::BadArgs, {}, std::nullopt};
    }
    UObject* gs = m_running && m_role == core::Role::Host ? first_live_of(L"GSSGameState") : nullptr;
    RawArray* queue = gs ? queue_of(gs) : nullptr;
    UClass* cls = queue ? m_loader.load_class(k_truck_path) : nullptr;
    core::GarbageCheck check = core::GarbageCheck::Failed;
    if (cls)
    {
        check = core::check_garbage_order(find_coming(*queue, k_truck) >= 0, truck_out());
    }
    if (check == core::GarbageCheck::Ok && !append_coming(*queue, cls))
    {
        check = core::GarbageCheck::Failed;
    }
    if (check != core::GarbageCheck::Ok)
    {
        log_info(k_system, std::format("player {} ordered the garbage truck; refused: {}", from,
                                       core::garbage_check_text(check)));
        return {core::ActionStatus::Denied, core::encode_garbage_refusal(check), std::nullopt};
    }
    ++m_orders;
    // What the game's own order fires after queueing; the garbage quest waits for it.
    Broadcast ordered(first_live_of(L"GlobalEventSubsystem"), L"OnTrashTruckOrdered");
    const int told = ordered.invoke();
    log_info(k_system, std::format("player {} ordered the garbage truck: queued here (ComingVehicles: {}); {}", from,
                                   coming_vehicles_text(field_object(gs, STR("AIManager"))),
                                   told < 0 ? std::string("OnTrashTruckOrdered not found")
                                            : std::format("OnTrashTruckOrdered told {} listener(s)", told)));
    return {};
}

} // namespace gsscoop::game
