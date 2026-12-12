#include "MaintenanceTools.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/RawTypes.h"
#include "game/events/GameEvents.h"
#include "game/maintenance/CashWear.h"
#include "game/maintenance/TrashBins.h"

#include <format>
#include <random>
#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr double k_count_interval = 2.0;
constexpr int k_most_litter = 30;
constexpr int k_most_dirt = 20;
constexpr int k_most_car_wash_trash = 10;
constexpr float k_ring_inner = 150.f;
constexpr float k_ring_outer = 450.f;
// The player's capsule is about 90 cm from its centre to the floor.
constexpr float k_litter_drop = 70.f;
constexpr float k_floor = 90.f;
constexpr const char* k_dirt_class = "/Game/Blueprints/AICharacters/SubDecals/DirtyActor_Dirt.DirtyActor_Dirt_C";

struct DirtRow
{
    const char* id;
    const char* name;
    const char* meta;
    core::RegisterDirt dirt;
};

constexpr DirtRow k_dirt_rows[] = {
    {"reg:clean", "Clean all registers", "Register durability to full", core::RegisterDirt::Clean},
    {"reg:half", "Registers half dirty", "Register durability to half", core::RegisterDirt::Half},
    {"reg:almost", "Registers almost blocked", "Just above the level where scanning stops",
     core::RegisterDirt::AlmostBlocked},
    {"reg:blocked", "Registers blocked", "Below the level where scanning stops, needs the sponge",
     core::RegisterDirt::Blocked},
};

std::vector<UObject*> live_of(const wchar_t* class_name)
{
    std::vector<UObject*> found;
    find_all_of(class_name, found);
    std::erase_if(found, [](UObject* o) { return !live_actor(o); });
    return found;
}

float float_field(UObject* obj, const wchar_t* name)
{
    const auto* p = obj ? obj->GetValuePtrByPropertyNameInChain<float>(name) : nullptr;
    return p ? *p : 0.f;
}

std::uint32_t seed()
{
    static std::random_device device;
    return device();
}

std::vector<std::string> trash_classes(UObject* game_state)
{
    std::vector<std::string> out;
    const auto* list =
        game_state ? game_state->GetValuePtrByPropertyNameInChain<RawArray>(STR("ValidCustomerTrashClass")) : nullptr;
    for (std::int32_t i = 0; list && list->data && i < list->num && i < 64; ++i)
    {
        auto* cls = reinterpret_cast<UClass**>(list->data)[i];
        if (cls)
        {
            out.push_back(narrow(cls->GetPathName()));
        }
    }
    return out;
}

} // namespace

void MaintenanceTools::forget()
{
    m_register_text.clear();
    m_bins = 0;
    m_next_count = 0;
}

void MaintenanceTools::count(double now)
{
    if (now < m_next_count)
    {
        return;
    }
    m_next_count = now + k_count_interval;
    const auto stations = live_of(STR("CashShop"));
    const auto first = stations.empty() ? std::nullopt : read_wear(stations.front());
    m_register_text =
        first ? std::format("{} registers, first at {:.0f} of {:.0f}", stations.size(), first->current, first->max)
              : std::format("{} registers", stations.size());
    m_bins = count_bins();
}

void MaintenanceTools::rows(const ToolContext& ctx, std::vector<core::ToolRow>& out)
{
    using core::ToolCategory;
    count(ctx.now);
    for (const auto& r : k_dirt_rows)
    {
        auto row = tool_row(r.id, ToolCategory::Maintenance, "RG", r.name, r.meta, "Set");
        row.have = m_register_text;
        out.push_back(row);
    }
    const std::string bins = std::format("{} bins", m_bins);
    auto row =
        tool_row("bins:fill", ToolCategory::Maintenance, "TB", "Fill all trash bins", "Every bin to full", "Fill");
    row.have = bins;
    out.push_back(row);
    row = tool_row("bins:empty", ToolCategory::Maintenance, "TB", "Empty all trash bins",
                   "Every bin to empty, bags in the container go too", "Empty");
    row.have = bins;
    out.push_back(row);
    out.push_back(tool_row("litter:drop", ToolCategory::Maintenance, "TR", "Drop litter around you",
                           "Customer trash, 1.5 to 4.5 m away, max 30", "Drop", true));
    out.push_back(tool_row("dirt:drop", ToolCategory::Maintenance, "TR", "Dirt stains around you",
                           "Floor dirt decals, 1.5 to 4.5 m away, max 20", "Drop", true));
    out.push_back(tool_row("carwash:clog", ToolCategory::Maintenance, "CW", "Clog the car wash",
                           "Trash in the pump, one piece per step, max 10", "Clog", true));
    out.push_back(tool_row("event:dennis", ToolCategory::Maintenance, "EV", "Send Dennis",
                           "The graffiti vandal comes now", "Send"));
}

ToolResult MaintenanceTools::registers(core::RegisterDirt dirt)
{
    const auto stations = live_of(STR("CashShop"));
    if (stations.empty())
    {
        return failed("no register on the map");
    }
    int set = 0;
    std::string sample;
    for (UObject* station : stations)
    {
        const auto now = read_wear(station);
        if (!now)
        {
            continue;
        }
        const auto wear =
            core::register_dirt(dirt, now->max, float_field(station, STR("BlockCashWhenReachThisDurability")));
        const auto applied = apply_wear(station, wear);
        if (applied.written)
        {
            ++set;
            sample = std::format("{:.0f} of {:.0f}{}", wear.current, wear.max, wear.critical ? ", critical" : "");
        }
    }
    m_next_count = 0;
    if (set == 0)
    {
        return failed("the registers' durability isn't writable");
    }
    return done(
        std::format("Set {} register{} {} ({})", set, set == 1 ? "" : "s", core::register_dirt_text(dirt), sample));
}

ToolResult MaintenanceTools::fill_bins()
{
    int filled = 0;
    for (UObject* bin : live_of(STR("TrashBin")))
    {
        const float max = float_field(bin, STR("MaxCapacity"));
        if (max > 0.f && bin_level(bin).capacity < max)
        {
            set_bin_level(bin, core::BinLevel{max, true});
            ++filled;
        }
    }
    return filled > 0 ? done(std::format("Filled {} trash bin{}", filled, filled == 1 ? "" : "s"))
                      : failed("no trash bin with room");
}

ToolResult MaintenanceTools::empty_bins()
{
    int emptied = 0;
    for (UObject* bin : live_of(STR("TrashBin")))
    {
        if (bin_level(bin).capacity > 0.f && empty_bin(bin))
        {
            ++emptied;
        }
    }
    return emptied > 0 ? done(std::format("Emptied {} trash bin{}", emptied, emptied == 1 ? "" : "s"))
                       : failed("every trash bin is already empty");
}

ToolResult MaintenanceTools::drop_litter(const ToolContext& ctx, core::GiveAmount amount)
{
    const auto classes = trash_classes(ctx.game_state);
    if (!ctx.pawn || classes.empty())
    {
        return failed("no player or GSSGameState.ValidCustomerTrashClass is empty");
    }
    core::Vec3 center = actor_location(ctx.pawn);
    center.z -= k_litter_drop;
    const auto points =
        core::scatter_around(center, core::spawn_count(amount, k_most_litter), k_ring_inner, k_ring_outer, seed());
    std::mt19937 rng{seed()};
    int spawned = 0;
    for (const auto& p : points)
    {
        const auto& cls = classes[std::uniform_int_distribution<std::size_t>(0, classes.size() - 1)(rng)];
        const core::Rot3 rot{0.f, std::uniform_real_distribution<float>(0.f, 360.f)(rng), 0.f};
        if (m_spawner.spawn(ctx.world, cls, core::Pose{p, rot, {}}))
        {
            ++spawned;
        }
    }
    return spawned > 0 ? done(std::format("Dropped {} pieces of litter around you", spawned))
                       : failed("no trash class could be spawned");
}

ToolResult MaintenanceTools::drop_dirt(const ToolContext& ctx, core::GiveAmount amount)
{
    if (!ctx.pawn)
    {
        return failed("no player");
    }
    core::Vec3 center = actor_location(ctx.pawn);
    center.z -= k_floor;
    const auto points =
        core::scatter_around(center, core::spawn_count(amount, k_most_dirt), k_ring_inner, k_ring_outer, seed());
    int spawned = 0;
    for (const auto& p : points)
    {
        if (m_spawner.spawn(ctx.world, k_dirt_class, core::Pose{p, {}, {}}))
        {
            ++spawned;
        }
    }
    return spawned > 0 ? done(std::format("Put {} dirt stains around you", spawned))
                       : failed("DirtyActor_Dirt_C could not be spawned");
}

ToolResult MaintenanceTools::clog_car_wash(core::GiveAmount amount)
{
    const auto washes = live_of(STR("CarWash"));
    if (washes.empty())
    {
        return failed("no car wash on the map");
    }
    const int pieces = core::spawn_count(amount, k_most_car_wash_trash);
    int calls = 0;
    for (UObject* wash : washes)
    {
        for (int i = 0; i < pieces; ++i)
        {
            FunctionCall call(wash, STR("SpawnTrash"));
            if (call.invoke())
            {
                ++calls;
            }
        }
    }
    return calls > 0 ? done(std::format("Asked {} car wash{} for {} piece{} of pump trash each", washes.size(),
                                        washes.size() == 1 ? "" : "es", pieces, pieces == 1 ? "" : "s"))
                     : failed("CarWash:SpawnTrash failed");
}

ToolResult MaintenanceTools::send_dennis(const ToolContext& ctx)
{
    for (UObject* event : active_events(ctx.game_state))
    {
        if (is_a(event, STR("Event_Denis_C")))
        {
            FunctionCall call(event, STR("ForceDenis"));
            return call.invoke() ? done("Sent Dennis to spray graffiti") : failed("Event_Denis_C:ForceDenis failed");
        }
    }
    return failed("the graffiti event isn't running on this save");
}

std::optional<ToolResult> MaintenanceTools::run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount)
{
    for (const auto& r : k_dirt_rows)
    {
        if (id == r.id)
        {
            return registers(r.dirt);
        }
    }
    if (id == "bins:fill")
    {
        return fill_bins();
    }
    if (id == "bins:empty")
    {
        return empty_bins();
    }
    if (id == "litter:drop")
    {
        return drop_litter(ctx, amount);
    }
    if (id == "dirt:drop")
    {
        return drop_dirt(ctx, amount);
    }
    if (id == "carwash:clog")
    {
        return clog_car_wash(amount);
    }
    if (id == "event:dennis")
    {
        return send_dennis(ctx);
    }
    return std::nullopt;
}

} // namespace gsscoop::game
