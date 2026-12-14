#include "CarWashTools.h"

#include "game/building/ToggleTable.h"
#include "game/engine/ActorRead.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/maintenance/CarWashParts.h"

#include <format>
#include <Unreal/FWeakObjectPtr.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr double k_count_interval = 2.0;

struct PumpRow
{
    const char* id;
    const char* name;
    const char* meta;
    const char* verb;
    core::PumpLevel level;
};

constexpr PumpRow k_pump_rows[] = {
    {"carwash:full", "Fill car wash pressure", "Pump water pressure to its maximum", "Fill", core::PumpLevel::Full},
    {"carwash:half", "Car wash pressure to half", "Pump water pressure to 50 percent", "Set", core::PumpLevel::Half},
    {"carwash:low", "Car wash pressure low", "Pump water pressure to 10 percent, trash soon", "Set",
     core::PumpLevel::Low},
    {"carwash:empty", "Empty car wash pressure", "Pump water pressure to 0", "Empty", core::PumpLevel::Empty},
};

const Prop<bool> k_lever_on{L"LeverIsOn"}; // GenericLever_BP_C

std::vector<UObject*> live_of(const wchar_t* class_name)
{
    std::vector<UObject*> found;
    find_all_of(class_name, found);
    std::erase_if(found, [](UObject* o) { return !live_actor(o); });
    return found;
}

// The station's AutomaticOnOffLever child actor, a GenericLever_BP_C.
UObject* auto_lever(UObject* station)
{
    UObject* component = field_object(station, STR("AutomaticOnOffLever"));
    return component ? actor_field(component, STR("ChildActor")) : nullptr;
}

std::string automatic_text(UObject* station)
{
    const auto lever = k_lever_on.get(auto_lever(station));
    return std::format("auto lever {}, {}", lever ? (*lever ? "on" : "off") : "not found",
                       station_automatic(station) ? "automatic" : "by hand");
}

} // namespace

void CarWashTools::forget()
{
    m_pressure_text.clear();
    m_trash = 0;
    m_next_count = 0;
}

void CarWashTools::count(double now)
{
    if (now < m_next_count)
    {
        return;
    }
    m_next_count = now + k_count_interval;
    const auto washes = live_of(STR("CarWash"));
    const auto pressure = washes.empty() ? std::nullopt : read_pressure(washes.front());
    m_pressure_text = pressure ? std::format("{:.0f} of {:.0f}", pressure->pressure, pressure->max) : "no car wash";
    m_trash = live_of(STR("CarWashTrash")).size();
    const auto stations = live_of(STR("CarWashStation"));
    m_automatic_text = stations.empty() ? "no wash station" : automatic_text(stations.front());
}

void CarWashTools::rows(const ToolContext& ctx, std::vector<core::ToolRow>& out)
{
    using core::ToolCategory;
    count(ctx.now);
    for (const auto& r : k_pump_rows)
    {
        auto row = tool_row(r.id, ToolCategory::Maintenance, "CW", r.name, r.meta, r.verb);
        row.have = m_pressure_text;
        out.push_back(row);
    }
    auto row = tool_row("carwash:trash", ToolCategory::Maintenance, "CW", "Remove pump trash",
                        "Destroys every piece of car wash trash so the pressure can recover", "Remove");
    row.have = std::format("{} pieces", m_trash);
    out.push_back(row);
    out.push_back(tool_row("carwash:finish", ToolCategory::Maintenance, "CW", "Wash the cars in the bays now",
                           "Finishes every car in a wash station: pays and the customer leaves", "Finish"));
    row = tool_row("carwash:auto", ToolCategory::Maintenance, "CW", "Switch the automatic car wash on",
                   "Pulls each station's auto lever as the host. Works from car wash level 5 (Unlocks, Automatic "
                   "car wash)",
                   "Switch");
    row.have = m_automatic_text;
    out.push_back(row);
}

// The lever's own click, so the station turns automatic the game's way and the door sync carries the lever.
ToolResult CarWashTools::automatic_on(const ToolContext& ctx)
{
    const auto stations = live_of(STR("CarWashStation"));
    int levers = 0;
    int pulled = 0;
    int automatic = 0;
    for (UObject* station : stations)
    {
        UObject* lever = auto_lever(station);
        if (!lever)
        {
            continue;
        }
        ++levers;
        if (k_lever_on.get(lever) != true && click_toggle(lever, ctx.pawn))
        {
            ++pulled;
        }
        automatic += station_automatic(station);
    }
    m_next_count = 0;
    if (levers == 0)
    {
        return failed(stations.empty() ? "no car wash station on the map" : "no station has an AutomaticOnOffLever");
    }
    const std::string text = std::format("Automatic car wash: pulled {} of {} auto levers; {} station{} now automatic",
                                         pulled, levers, automatic, automatic == 1 ? " is" : "s are");
    return automatic > 0 ? done(text + ". Clients follow the lever through the door sync")
                         : failed(text + ". The car wash has to be level 5 (Unlocks, Automatic car wash)");
}

ToolResult CarWashTools::set_pressure(core::PumpLevel level)
{
    const auto washes = live_of(STR("CarWash"));
    if (washes.empty())
    {
        return failed("no car wash on the map");
    }
    int set = 0;
    std::string sample;
    for (UObject* wash : washes)
    {
        const auto now = read_pressure(wash);
        if (!now || now->max <= 0.f)
        {
            continue;
        }
        const core::WashPressure target{core::pump_pressure(level, now->max), now->max};
        if (apply_pressure(wash, target))
        {
            ++set;
            sample = std::format("{:.0f} of {:.0f}", target.pressure, target.max);
        }
    }
    m_next_count = 0;
    return set > 0 ? done(std::format("Set the car wash pressure to {} ({})", core::pump_level_text(level), sample))
                   : failed("the pump pressure isn't readable or CarWash:SetWaterPressure failed");
}

ToolResult CarWashTools::remove_trash()
{
    int removed = 0;
    for (UObject* piece : live_of(STR("CarWashTrash")))
    {
        FWeakObjectPtr weak(piece);
        destroy_actor(weak);
        ++removed;
    }
    m_next_count = 0;
    return removed > 0 ? done(std::format("Removed {} piece{} of car wash trash", removed, removed == 1 ? "" : "s"))
                       : failed("no car wash trash on the map");
}

ToolResult CarWashTools::finish_cars()
{
    int finished = 0;
    for (UObject* station : live_of(STR("CarWashStation")))
    {
        if (station_car(station) && finish_wash(station))
        {
            ++finished;
        }
    }
    return finished > 0 ? done(std::format("Finished the car in {} wash station{}", finished, finished == 1 ? "" : "s"))
                        : failed("no car in a wash station");
}

std::optional<ToolResult> CarWashTools::run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount)
{
    (void)amount;
    for (const auto& r : k_pump_rows)
    {
        if (id == r.id)
        {
            return set_pressure(r.level);
        }
    }
    if (id == "carwash:trash")
    {
        return remove_trash();
    }
    if (id == "carwash:finish")
    {
        return finish_cars();
    }
    if (id == "carwash:auto")
    {
        return automatic_on(ctx);
    }
    return std::nullopt;
}

} // namespace gsscoop::game
