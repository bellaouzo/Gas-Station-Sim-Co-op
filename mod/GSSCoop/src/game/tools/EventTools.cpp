#include "EventTools.h"

#include "core/protocol/EventMessages.h"
#include "core/tools/ClockJump.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/events/GameEvents.h"
#include "WorldTools.h"

#include <algorithm>
#include <format>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_storm_class = "/Game/Blueprints/Events/Events/Event_SandstormSpawn.Event_SandstormSpawn_C";
constexpr std::int64_t k_storm_minutes = 60;
// Where and how Event_Elvis_C spawns him at 22:00.
constexpr const char* k_elvis_class = "/Game/Blueprints/AICharacters/ElvisNew.ElvisNew_C";
constexpr core::Pose k_elvis_home{{6423.f, 8579.f, -748.f}, {1.f, 1.f, 1.f}, {}};
constexpr std::uint8_t k_auto_ai = 3; // EAutoPossessAI::PlacedInWorldOrSpawned, the class default
// What Event_Thief_C opens once its hour comes; its Construct takes the stock.
constexpr const char* k_thief_note = "/Game/UI/UI_Brushes/Notification_Widget/WBP_MagazineThief.WBP_MagazineThief_C";
constexpr float k_fuel_order_step = 1000.f;
constexpr float k_fuel_order_most = 10000.f;
constexpr double k_litter_interval = 3.0;
constexpr double k_queue_interval = 0.5;

core::EventClock event_clock(const core::GameTime& t)
{
    return {t.days, t.hours, t.minutes, t.time_of_day};
}

UObject* pending_fuel(UObject* game_state)
{
    return field_object(game_state, L"ProductsInventory");
}

std::optional<float> pending_litres(UObject* pending)
{
    const auto* field =
        pending ? pending->GetValuePtrByPropertyNameInChain<float>(STR("CurrentFuelCapacity")) : nullptr;
    return field ? std::optional<float>(*field) : std::nullopt;
}

} // namespace

void EventTools::forget()
{
    m_litter.clear();
    m_truck.clear();
    m_tanker.clear();
    m_litter_count = 0;
    m_next_litter = 0;
}

void EventTools::tick(const ToolContext& ctx)
{
    if (ctx.now < m_next_queue || !ctx.game_state)
    {
        return;
    }
    m_next_queue = ctx.now + k_queue_interval;
    m_truck.tick(ctx.game_state, ctx.now);
    m_tanker.tick(ctx.game_state, ctx.now);
}

UObject* EventTools::storm(const ToolContext& ctx)
{
    for (UObject* event : active_events(ctx.game_state))
    {
        if (is_a(event, L"Event_SandstormSpawn_C"))
        {
            return event;
        }
    }
    return nullptr;
}

void EventTools::rows(const ToolContext& ctx, std::vector<core::ToolRow>& out)
{
    using core::ToolCategory;
    const bool storming = storm(ctx) != nullptr;
    auto row =
        tool_row("event:sandstorm", ToolCategory::Customers, "EV", "Start sandstorm", "Desert only, one hour", "Start");
    row.have = storming ? "running" : "";
    out.push_back(row);
    if (storming)
    {
        out.push_back(tool_row("event:endstorm", ToolCategory::Customers, "EV", "End sandstorm",
                               "Ends on the next game minute", "End"));
    }
    out.push_back(tool_row("event:ruins", ToolCategory::Customers, "EV", "Remove sandstorm ruins",
                           "Every ruin the storms left", "Remove"));
    out.push_back(tool_row("event:elvis", ToolCategory::Customers, "EV", "Send Elvis",
                           "The Halloween ghost walks the station now", "Send"));
    out.push_back(tool_row("event:thief", ToolCategory::Customers, "EV", "Send thief",
                           "Robs the warehouse now, as the hourly event does", "Send"));
    if (ctx.now >= m_next_litter)
    {
        m_next_litter = ctx.now + k_litter_interval;
        const auto seen = m_litter.scan();
        m_litter_count =
            static_cast<std::size_t>(std::count_if(seen.begin(), seen.end(), [](const auto& l) { return l.loose; }));
    }
    row = tool_row("event:clean", ToolCategory::Customers, "EV", "Clean the station", "All trash and dirt", "Clean");
    row.have = std::format("{} pieces", m_litter_count);
    out.push_back(row);
    out.push_back(tool_row("event:quest", ToolCategory::Customers, "QU", "Skip quest", "The current quest", "Skip"));

    out.push_back(
        tool_row("delivery:both", ToolCategory::Customers, "DE", "Call delivery now", "Truck and tanker", "Call"));
    out.push_back(tool_row("delivery:truck", ToolCategory::Customers, "DE", "Call the delivery truck",
                           "Brings what was ordered", "Call"));
    const auto pending = pending_litres(pending_fuel(ctx.game_state));
    const std::string waiting = pending ? std::format("pending {} L", core::grouped(*pending)) : std::string();
    row = tool_row("delivery:tanker", ToolCategory::Fuel, "FU", "Call a tanker", "Brings the pending fuel", "Call");
    row.have = waiting;
    out.push_back(row);
    row = tool_row("fuel:order", ToolCategory::Fuel, "FU", "Order fuel, free",
                   "Pending fuel, 1,000 L per step, then a tanker", "Order", true);
    row.have = waiting;
    out.push_back(row);
}

ToolResult EventTools::controller_cheat(const ToolContext& ctx, const wchar_t* function, const char* text)
{
    FunctionCall call(ctx.controller, function);
    if (!call.valid() || !call.invoke())
    {
        return failed(std::format("GSSPlayerController:{} failed", narrow(function)));
    }
    return done(text);
}

ToolResult EventTools::start_sandstorm(const ToolContext& ctx)
{
    if (storm(ctx))
    {
        return failed("a sandstorm is already running");
    }
    const auto now = read_clock(ctx.game_state, nullptr);
    if (!now)
    {
        return failed("the game clock isn't readable");
    }
    const core::RunningEvent event{k_storm_class, event_clock(*now), event_clock(core::shifted(*now, k_storm_minutes))};
    if (!spawn_event(m_classes, ctx.controller, event))
    {
        return failed("GSSFunctionLibrary:SpawnEvent failed");
    }
    return done(storm(ctx) ? "Started a sandstorm" : "Asked for a sandstorm, but no storm event is running");
}

ToolResult EventTools::end_sandstorm(const ToolContext& ctx)
{
    UObject* event = storm(ctx);
    return event && end_event(event) ? done("Ended the sandstorm") : failed("no sandstorm to end");
}

ToolResult EventTools::send_elvis(const ToolContext& ctx)
{
    // The replica spawner turns AI off; the game's Elvis walks with his own AI controller.
    UObject* elvis = m_classes.spawn(ctx.world, k_elvis_class, k_elvis_home, [](UObject* actor) {
        if (auto* auto_ai = actor->GetValuePtrByPropertyNameInChain<std::uint8_t>(STR("AutoPossessAI")))
        {
            *auto_ai = k_auto_ai;
        }
    });
    return elvis ? done("Sent Elvis from his spawn point") : failed("couldn't spawn ElvisNew_C");
}

// The event's own last step, without its hour, distance and minigame checks.
ToolResult EventTools::send_thief(const ToolContext& ctx)
{
    UClass* cls = m_classes.load_class(k_thief_note);
    auto* library = find_object_as<UObject>(STR("/Script/UMG.Default__WidgetBlueprintLibrary"));
    FunctionCall create(library, STR("Create"));
    if (!cls || !ctx.controller || !create.set<UObject*>("WorldContextObject", ctx.controller) ||
        !create.set<UObject*>("WidgetType", cls) || !create.invoke())
    {
        return failed("couldn't create WBP_MagazineThief_C");
    }
    UObject* note = create.get<UObject*>("ReturnValue").value_or(nullptr);
    FunctionCall add(note, STR("AddToViewport"));
    if (!note || !add.set<std::int32_t>("ZOrder", 0) || !add.invoke())
    {
        return failed("couldn't show the thief note");
    }
    return done("Sent the warehouse thief; an empty warehouse loses nothing");
}

ToolResult EventTools::clean(const ToolContext& ctx)
{
    (void)ctx;
    std::size_t removed = 0;
    for (const auto& seen : m_litter.scan())
    {
        if (seen.loose)
        {
            m_litter.destroy(seen.handle);
            ++removed;
        }
    }
    m_litter_count = 0;
    return done(std::format("Cleaned the station ({} pieces of trash and dirt)", removed));
}

ToolResult EventTools::order_fuel(const ToolContext& ctx, core::GiveAmount amount)
{
    UObject* pending = pending_fuel(ctx.game_state);
    const auto before = pending_litres(pending);
    if (!before)
    {
        return failed("GSSGameState.ProductsInventory isn't readable");
    }
    const float litres = amount == core::GiveAmount::Max
                             ? k_fuel_order_most
                             : static_cast<float>(core::amount_count(amount, 0)) * k_fuel_order_step;
    FunctionCall call(pending, STR("AddFuel"));
    if (call.set<float>("Amount", litres))
    {
        call.invoke();
    }
    // AddFuel may cap the pending fuel like a tank; the order screen's total is just this field.
    auto* field = pending->GetValuePtrByPropertyNameInChain<float>(STR("CurrentFuelCapacity"));
    if (*field < *before + litres - 0.5f)
    {
        *field = *before + litres;
    }
    m_tanker.want();
    return done(std::format("Ordered {} L of fuel for free; a tanker is called", core::grouped(litres)));
}

ToolResult EventTools::call(const ToolContext& ctx, bool truck, bool tanker)
{
    (void)ctx;
    if (truck)
    {
        m_truck.want();
    }
    if (tanker)
    {
        m_tanker.want();
    }
    return done(truck && tanker ? "Called the delivery truck and a tanker"
                : truck         ? "Called the delivery truck"
                                : "Called a tanker");
}

std::optional<ToolResult> EventTools::run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount)
{
    if (id == "event:sandstorm")
    {
        return start_sandstorm(ctx);
    }
    if (id == "event:endstorm")
    {
        return end_sandstorm(ctx);
    }
    if (id == "event:ruins")
    {
        return controller_cheat(ctx, STR("Cheat_RemoveAllRuins"), "Removed the sandstorm ruins");
    }
    if (id == "event:elvis")
    {
        return send_elvis(ctx);
    }
    if (id == "event:thief")
    {
        return send_thief(ctx);
    }
    if (id == "event:clean")
    {
        return clean(ctx);
    }
    if (id == "event:quest")
    {
        return controller_cheat(ctx, STR("Cheat_SkipQuest"), "Skipped the current quest");
    }
    if (id == "fuel:order")
    {
        return order_fuel(ctx, amount);
    }
    if (id == "delivery:both")
    {
        return call(ctx, true, true);
    }
    if (id == "delivery:truck")
    {
        return call(ctx, true, false);
    }
    if (id == "delivery:tanker")
    {
        return call(ctx, false, true);
    }
    return std::nullopt;
}

} // namespace gsscoop::game
