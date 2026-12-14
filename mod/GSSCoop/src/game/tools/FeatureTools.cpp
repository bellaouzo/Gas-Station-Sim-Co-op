#include "FeatureTools.h"

#include "BuildingTools.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/events/GameEvents.h"
#include "game/quests/UnlockTags.h"
#include "game/vehicles/PlayerVehicles.h"

#include <format>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{

using namespace RC::Unreal;

struct FeatureTools::Card
{
    const char* id;
    const char* name;
    const char* meta;
    const char* tab; // the card's UI.UnlockableWidgets.Tabs tag
    std::int32_t station_level;
};

namespace
{

// PC_Services_C.CardsToCreate: the garbage and loan cards check their tab tag, the wall repaint (station painting)
// card no tag but the gas station at level 5. Quest 77 unlocks Tabs.StationPainting with that level.
const FeatureTools::Card k_cards[] = {
    {"feature:painting", "Unlock station painting (PC Services)",
     "Services and painting tab tags, and the gas station raised to level 5, which the card needs. Reopen the PC",
     "StationPainting", 5},
    {"feature:garbage", "Unlock garbage truck order (PC Services)", "Services and garbage tab tags. Reopen the PC",
     "Garbage", 0},
    {"feature:loan", "Unlock bank loan (PC Services)",
     "Services and loan tab tags. The bank offers a loan while none is running. Reopen the PC", "Loan", 0},
};

// DA_CarWash_DemoMapka.AutomaticCarWashLevelTrigger; CarWash:IsAutomaticUnlocked compares the level with it.
constexpr std::int32_t k_automatic_level = 5;
// The sewer room under the car wash, by the pump trash (actor dump: CarWashTrashVolume_1 at 3460, 14500, -1620,
// quest 70's zone at 3330, 14640, -1630). A little above the floor; the player drops onto it.
constexpr core::Vec3 k_pump_room{3330.f, 14640.f, -1560.f};

// The way down by the car wash (the manhole and door 01) and the entrance behind the station (door 02). The
// locked door is opened by a switch elsewhere and isn't on the way.
const wchar_t* const k_sewer_doors[] = {L"SewerManhole_01_BP_C", L"SewerDoor_01_BP_C", L"SewerDoor_02_BP_C"};
const Prop<std::uint8_t> k_door_state{L"ActiveDoorState"}; // EDoorState: OPEN 0, CLOSED 1, LOCKED 2
constexpr std::uint8_t k_door_open = 0;

std::vector<UObject*> live_of(const wchar_t* class_name)
{
    std::vector<UObject*> found;
    find_all_of(class_name, found);
    std::erase_if(found, [](UObject* o) { return !live_actor(o); });
    return found;
}

std::vector<UObject*> sewer_doors()
{
    std::vector<UObject*> out;
    for (const wchar_t* cls : k_sewer_doors)
    {
        for (UObject* door : live_of(cls))
        {
            out.push_back(door);
        }
    }
    return out;
}

std::size_t open_doors(const std::vector<UObject*>& doors)
{
    std::size_t open = 0;
    for (UObject* door : doors)
    {
        open += k_door_state.get(door) == k_door_open;
    }
    return open;
}

std::optional<bool> automatic_unlocked(UObject* car_wash)
{
    FunctionCall call(car_wash, STR("IsAutomaticUnlocked"));
    return car_wash && call.invoke() ? call.get<bool>("ReturnValue") : std::nullopt;
}

UObject* rudy()
{
    const auto found = live_of(STR("Digger"));
    return found.empty() ? nullptr : found.front();
}

std::string tag_text(const UnlockTags::Applied& tags)
{
    return std::format("{} tags set{}", tags.changed, tags.failed ? std::format(", {} failed", tags.failed) : "");
}

} // namespace

UObject* FeatureTools::manager(const ToolContext& ctx)
{
    return m_singletons.find(L"ActionManagerSubsystem", ctx.now);
}

std::string FeatureTools::locked_text(const ToolContext& ctx, const core::UnlockSet& set)
{
    const auto locked = UnlockTags::still_locked(manager(ctx), set);
    if (!locked)
    {
        return {};
    }
    return *locked == 0 ? std::string("tags unlocked") : std::format("{} tags locked", *locked);
}

void FeatureTools::rows(const ToolContext& ctx, std::vector<core::ToolRow>& out)
{
    unlock_rows(ctx, out);
    world_rows(ctx, out);
}

void FeatureTools::unlock_rows(const ToolContext& ctx, std::vector<core::ToolRow>& out)
{
    using core::ToolCategory;
    const auto station = m_building.level_of(ctx, "Gas_Station");
    for (const Card& card : k_cards)
    {
        auto row = tool_row(card.id, ToolCategory::Unlocks, "UN", card.name, card.meta, "Unlock");
        row.have = locked_text(ctx, core::services_unlocks(card.tab));
        if (card.station_level > 0 && station)
        {
            row.have += std::format(", gas station level {}", *station);
        }
        out.push_back(std::move(row));
    }
    auto row =
        tool_row("feature:sewer", ToolCategory::Unlocks, "UN", "Open the sewer (car wash pump room)",
                 "Sewer, manhole and pump trash tags; opens the manhole by the car wash and both sewer doors", "Open");
    const auto doors = sewer_doors();
    row.have = std::format("{} of {} doors open, {}", open_doors(doors), doors.size(),
                           locked_text(ctx, core::sewer_unlocks()));
    out.push_back(std::move(row));
    row = tool_row("feature:autowash", ToolCategory::Unlocks, "UN", "Automatic car wash (car wash to level 5)",
                   "Car wash tags and the car wash raised to level 5, where its auto lever works. Then pull the "
                   "lever or use Switch the automatic car wash on",
                   "Unlock");
    const auto wash_level = m_building.level_of(ctx, "CarWash");
    const auto automatic = automatic_unlocked(actor_field(ctx.game_state, STR("CarWash")));
    row.have = std::format("level {}, automatic {}", wash_level ? std::to_string(*wash_level) : "?",
                           automatic ? (*automatic ? "unlocked" : "locked") : "unknown");
    out.push_back(std::move(row));
    row = tool_row("feature:digger", ToolCategory::Unlocks, "UN", "Unlock Rudy (digger) and fill its fuel",
                   "Digger tag (quest 5) and Rudy's tank to full", "Unlock");
    const auto fuel = read_fuel(rudy());
    row.have = locked_text(ctx, core::digger_unlocks()) +
               (fuel ? std::format(", fuel {:.0f} of {:.0f} L", fuel->level, fuel->capacity) : std::string());
    out.push_back(std::move(row));
}

void FeatureTools::world_rows(const ToolContext&, std::vector<core::ToolRow>& out)
{
    using core::ToolCategory;
    auto row = tool_row("feature:dune", ToolCategory::Customers, "EV", "Spawn a sand dune for Rudy",
                        "At a free sandstorm spawner; clients get it through the ruins sync", "Spawn");
    std::size_t held = 0;
    const auto spawners = live_of(STR("RuinSpawner"));
    for (UObject* spawner : spawners)
    {
        held += spawned_ruin(spawner) != nullptr;
    }
    row.have = std::format("{} of {} spawners hold one", held, spawners.size());
    out.push_back(std::move(row));
    out.push_back(tool_row("feature:pumproom", ToolCategory::World, "TP", "Teleport to the car wash pump room",
                           "Puts the host in the sewer under the car wash, by the pump trash. Only the host moves",
                           "Go"));
}

ToolResult FeatureTools::services(const ToolContext& ctx, const Card& card)
{
    UObject* actions = manager(ctx);
    if (!actions)
    {
        return failed("no ActionManagerSubsystem here");
    }
    const auto tags = UnlockTags::unlock(actions, core::services_unlocks(card.tab));
    std::string text = std::format("{}: {}", card.name, tag_text(tags));
    if (card.station_level > 0)
    {
        const std::string raise = m_building.raise_to(ctx, "Gas_Station", "gas station", card.station_level);
        text += raise.empty() ? std::format("; the gas station is already level {}", card.station_level) : raise;
    }
    text += ". Reopen the PC Services tab; clients get the tags at once and reopen theirs";
    return tags.failed == 0 ? done(text) : failed(text);
}

ToolResult FeatureTools::sewer(const ToolContext& ctx)
{
    UObject* actions = manager(ctx);
    if (!actions)
    {
        return failed("no ActionManagerSubsystem here");
    }
    const auto tags = UnlockTags::unlock(actions, core::sewer_unlocks());
    const auto doors = sewer_doors();
    int opened = 0;
    int refused = 0;
    for (UObject* door : doors)
    {
        if (k_door_state.get(door) == k_door_open)
        {
            continue;
        }
        FunctionCall call(door, STR("SetDoorState"));
        const bool ok =
            call.set<std::uint8_t>("NewState", k_door_open) && call.invoke() && k_door_state.get(door) == k_door_open;
        ++(ok ? opened : refused);
    }
    std::string text = std::format("Sewer: {}; opened {} of {} doors{}", tag_text(tags), opened, doors.size(),
                                   refused ? std::format(", {} refused Door:SetDoorState", refused) : "");
    text += doors.empty() ? "; no sewer doors found (Undergound_Chamber not loaded?)"
                          : ". Clients follow the doors through the door sync";
    return tags.failed == 0 && refused == 0 && !doors.empty() ? done(text) : failed(text);
}

ToolResult FeatureTools::automatic_wash(const ToolContext& ctx)
{
    UObject* actions = manager(ctx);
    if (!actions)
    {
        return failed("no ActionManagerSubsystem here");
    }
    const auto tags = UnlockTags::unlock(actions, core::car_wash_unlocks());
    const std::string raise = m_building.raise_to(ctx, "CarWash", "car wash", k_automatic_level);
    std::string text = std::format("Automatic car wash: {}", tag_text(tags));
    text += raise.empty() ? std::format("; the car wash is already level {} or more", k_automatic_level) : raise;
    text += ". Clients follow the level; then pull the auto lever or use Switch the automatic car wash on";
    return tags.failed == 0 && (raise.empty() || raise.starts_with("; raising")) ? done(text) : failed(text);
}

ToolResult FeatureTools::digger(const ToolContext& ctx)
{
    UObject* actions = manager(ctx);
    if (!actions)
    {
        return failed("no ActionManagerSubsystem here");
    }
    const auto tags = UnlockTags::unlock(actions, core::digger_unlocks());
    std::string text = std::format("Rudy: {}", tag_text(tags));
    UObject* vehicle = rudy();
    const auto fuel = read_fuel(vehicle);
    if (!fuel)
    {
        text += "; Rudy or its fuel isn't readable here";
    }
    else if (fuel->capacity - fuel->level < 0.5f)
    {
        text += std::format("; its tank is already full ({:.0f} L)", fuel->level);
    }
    else
    {
        const bool added = add_fuel(vehicle, fuel->capacity - fuel->level);
        const auto after = read_fuel(vehicle).value_or(*fuel);
        text += added ? std::format("; fuel {:.0f} to {:.0f} of {:.0f} L, clients follow through the fuel sync",
                                    fuel->level, after.level, after.capacity)
                      : "; InventoryComponent:AddFuel failed";
    }
    return tags.failed == 0 && fuel ? done(text) : failed(text);
}

ToolResult FeatureTools::dune(const ToolContext& ctx)
{
    const auto spawners = live_of(STR("RuinSpawner"));
    UObject* best = nullptr;
    float best_d2 = 0.f;
    const core::Vec3 me = ctx.pawn ? actor_location(ctx.pawn) : core::Vec3{};
    for (UObject* spawner : spawners)
    {
        if (spawned_ruin(spawner))
        {
            continue;
        }
        const core::Vec3 at = actor_location(spawner);
        const float d2 = (at.x - me.x) * (at.x - me.x) + (at.y - me.y) * (at.y - me.y);
        if (!best || d2 < best_d2)
        {
            best = spawner;
            best_d2 = d2;
        }
    }
    if (!best)
    {
        return failed(spawners.empty() ? "no RuinSpawner on this map" : "every sandstorm spawner already holds a dune");
    }
    if (!try_spawn_ruin(best) || !spawned_ruin(best))
    {
        return failed("RuinSpawner:TrySpawnRuin made no dune");
    }
    const core::Vec3 at = actor_location(spawned_ruin(best));
    return done(std::format("Spawned a sand dune at ({:.0f}, {:.0f}, {:.0f}), the free spawner nearest the host; "
                            "clients get it through the ruins sync",
                            at.x, at.y, at.z));
}

ToolResult FeatureTools::pump_room(const ToolContext& ctx)
{
    if (!ctx.pawn)
    {
        return failed("no host character");
    }
    FunctionCall call(ctx.pawn, STR("K2_SetActorLocation"));
    if (!call.set<core::Vec3>("NewLocation", k_pump_room) || !call.set<bool>("bTeleport", true) || !call.invoke())
    {
        return failed("Actor:K2_SetActorLocation failed");
    }
    const core::Vec3 at = actor_location(ctx.pawn);
    return done(std::format("Moved the host to the car wash pump room ({:.0f}, {:.0f}, {:.0f}); the way out is the "
                            "ladder up to the manhole (Open the sewer first)",
                            at.x, at.y, at.z));
}

std::optional<ToolResult> FeatureTools::run(const ToolContext& ctx, std::string_view id, core::GiveAmount)
{
    for (const Card& card : k_cards)
    {
        if (id == card.id)
        {
            return services(ctx, card);
        }
    }
    if (id == "feature:sewer")
    {
        return sewer(ctx);
    }
    if (id == "feature:autowash")
    {
        return automatic_wash(ctx);
    }
    if (id == "feature:digger")
    {
        return digger(ctx);
    }
    if (id == "feature:dune")
    {
        return dune(ctx);
    }
    if (id == "feature:pumproom")
    {
        return pump_room(ctx);
    }
    return std::nullopt;
}

} // namespace gsscoop::game
