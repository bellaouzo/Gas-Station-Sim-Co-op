#include "CustomerTools.h"

#include "core/tools/ToolPresets.h"
#include "game/customers/CustomerActors.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"

#include <algorithm>
#include <format>
#include <random>
#include <Unreal/AActor.hpp>
#include <Unreal/FWeakObjectPtr.hpp>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr int k_most_at_once = 10;
constexpr int k_most_rush_rounds = 3;
constexpr double k_count_interval = 2.0;

struct Kind
{
    const char* id;
    const char* name;
    const char* meta;
    std::uint8_t type; // ECustomerType
    const char* what;
};

constexpr Kind k_kinds[] = {
    {"cust:fuel", "Fuel customer", "Car that wants fuel at the pumps", 0, "fuel customer"},
    {"cust:shop", "Shopping customer", "Car whose driver shops and pays at the register", 3, "shopping customer"},
    {"cust:repair", "Garage customer", "Car for the garage (repair, tires)", 1, "garage customer"},
    {"cust:wash", "Car wash customer", "Car for the car wash", 2, "car wash customer"},
    {"cust:icecream", "Ice cream customer", "Needs the ice cream stand", 4, "ice cream customer"},
    {"cust:wc", "Toilet customer", "Needs the toilet", 8, "toilet customer"},
};

std::mt19937& rng()
{
    static std::mt19937 engine{std::random_device{}()};
    return engine;
}

std::vector<UObject*> live_points(UObject* game_state)
{
    std::vector<UObject*> live;
    const auto* points =
        game_state ? game_state->GetValuePtrByPropertyNameInChain<RawArray>(STR("AISpawnPoint")) : nullptr;
    for (std::int32_t i = 0; points && points->data && i < points->num && i < 256; ++i)
    {
        UObject* point = reinterpret_cast<UObject**>(points->data)[i];
        if (live_actor(point))
        {
            live.push_back(point);
        }
    }
    std::shuffle(live.begin(), live.end(), rng());
    return live;
}

bool delivery_car(UObject* car)
{
    return car && (is_a(car, STR("ProductsTruck_BP_C")) || is_a(car, STR("OilTruck_BP_C")));
}

// The customers on the map, delivery drivers left out.
std::vector<UObject*> customers()
{
    std::vector<UObject*> controllers;
    find_all_of(STR("AI_Human_C"), controllers);
    std::vector<UObject*> out;
    for (UObject* controller : controllers)
    {
        UObject* pawn = customer_of(controller);
        if (pawn && live_actor(pawn) && !delivery_car(actor_field(pawn, STR("Vehicle"))))
        {
            out.push_back(pawn);
        }
    }
    return out;
}

FName name_of(const wchar_t* text)
{
    return FName(text, FNAME_Add);
}

} // namespace

void CustomerTools::forget()
{
    m_customers = 0;
    m_next_count = 0;
}

void CustomerTools::rows(const ToolContext& ctx, std::vector<core::ToolRow>& out)
{
    using core::ToolCategory;
    for (const auto& kind : k_kinds)
    {
        out.push_back(tool_row(kind.id, ToolCategory::Customers, "CU", kind.name, kind.meta, "Spawn", true));
    }
    out.push_back(tool_row("cust:rush", ToolCategory::Customers, "CU", "Customer rush",
                           "One fuel, shopping, garage and car wash customer per step", "Spawn", true));
    out.push_back(tool_row("cust:walkin", ToolCategory::Customers, "CU", "Walk-in customer",
                           "On foot, no car; maps with a walk-in spawn point", "Spawn", true));
    out.push_back(
        tool_row("cust:vip", ToolCategory::Customers, "CU", "VIP customer", "The game's VIP customer", "Spawn"));
    out.push_back(
        tool_row("cust:bus", ToolCategory::Customers, "CU", "Party bus", "The game's party bus event", "Spawn"));
    out.push_back(tool_row("cust:tow", ToolCategory::Customers, "CU", "Tow truck", "The game's tow truck", "Spawn"));

    if (ctx.now >= m_next_count)
    {
        m_next_count = ctx.now + k_count_interval;
        m_customers = customers().size();
    }
    const std::string have = std::format("{} customers", m_customers);
    auto row = tool_row("cust:home", ToolCategory::Customers, "CU", "Send customers home",
                        "Every customer leaves, as when the station closes", "Send");
    row.have = have;
    out.push_back(row);
    row = tool_row("cust:clear", ToolCategory::Customers, "CU", "Remove all customers",
                   "Gone at once with their cars; delivery trucks stay", "Remove");
    row.have = have;
    out.push_back(row);
}

ToolResult CustomerTools::spawn(const ToolContext& ctx, std::uint8_t type, const char* what, int count)
{
    UObject* ai = field_object(ctx.game_state, L"AIManager");
    const auto points = live_points(ctx.game_state);
    if (!ai || points.empty())
    {
        return failed("no AIManager or spawn point");
    }
    int asked = 0;
    for (int i = 0; i < count; ++i)
    {
        FunctionCall call(ai, STR("TrySpawnVehicleForCustomerType"));
        if (call.set<UObject*>("SpawnPoint", points[static_cast<std::size_t>(i) % points.size()]) &&
            call.set<std::uint8_t>("CustomerType", type) && call.set<bool>("bIgnoreLimit", true) && call.invoke())
        {
            ++asked;
        }
    }
    if (asked == 0)
    {
        return failed("AIManager:TrySpawnVehicleForCustomerType failed");
    }
    if (asked == 1)
    {
        return done(std::format("Spawned a {} at {}", what, narrow(points[0]->GetName())));
    }
    return done(std::format("Spawned {} {}s across {} spawn points", asked, what,
                            std::min<std::size_t>(points.size(), static_cast<std::size_t>(asked))));
}

ToolResult CustomerTools::rush(const ToolContext& ctx, core::GiveAmount amount)
{
    const int rounds = core::spawn_count(amount, k_most_rush_rounds);
    int ok = 0;
    for (const auto& kind : k_kinds)
    {
        if (kind.type <= 3 && spawn(ctx, kind.type, kind.what, rounds).ok)
        {
            ++ok;
        }
    }
    return ok > 0 ? done(std::format("Customer rush: {} of each of {} kinds (fuel, shopping, garage, car wash)", rounds,
                                     ok))
                  : failed("no AIManager or spawn point");
}

ToolResult CustomerTools::walk_in(const ToolContext& ctx, core::GiveAmount amount)
{
    UObject* ai = field_object(ctx.game_state, L"AIManager");
    std::vector<UObject*> points;
    find_all_of(STR("NoCarAISpawnPoint"), points);
    std::erase_if(points, [](UObject* p) { return !live_actor(p); });
    if (!ai || points.empty())
    {
        return failed("this map has no walk-in spawn point (NoCarAISpawnPoint)");
    }
    std::shuffle(points.begin(), points.end(), rng());
    const int count = core::spawn_count(amount, k_most_at_once);
    int asked = 0;
    for (int i = 0; i < count; ++i)
    {
        FunctionCall call(ai, STR("TrySpawnNoCarCustomer"));
        if (call.set<UObject*>("SpawnPoint", points[static_cast<std::size_t>(i) % points.size()]) && call.invoke())
        {
            ++asked;
        }
    }
    return asked > 0 ? done(std::format("Asked for {} walk-in customer{}", asked, asked == 1 ? "" : "s"))
                     : failed("AIManager:TrySpawnNoCarCustomer failed");
}

ToolResult CustomerTools::controller_cheat(const ToolContext& ctx, const wchar_t* function, const char* text)
{
    FunctionCall call(ctx.controller, function);
    if (!call.valid() || !call.invoke())
    {
        return failed(std::format("GSSPlayerController:{} failed", narrow(function)));
    }
    return done(text);
}

ToolResult CustomerTools::send_home(const ToolContext& ctx)
{
    const std::size_t before = customers().size();
    FunctionCall call(ctx.game_state, STR("SendAllNpcsHome"));
    if (!call.set<FName>("Reason", name_of(STR("HostTools"))) || !call.set<bool>("bResetCarLifts", false) ||
        !call.set<bool>("bDennis", false) || !call.set<bool>("bEmployees", false) ||
        !call.set<bool>("bDelivery", false) || !call.invoke())
    {
        return failed("GSSGameState:SendAllNpcsHome failed");
    }
    return done(std::format("Sent every customer home ({} on the map)", before));
}

ToolResult CustomerTools::remove_all(const ToolContext& ctx)
{
    (void)ctx;
    int removed = 0;
    for (UObject* pawn : customers())
    {
        const FWeakObjectPtr car(actor_field(pawn, STR("Vehicle")));
        FunctionCall(pawn, STR("DestroySelf")).invoke();
        if (auto* left = static_cast<AActor*>(car.Get()))
        {
            left->K2_DestroyActor();
        }
        ++removed;
    }
    m_next_count = 0;
    return done(std::format("Removed {} customers and their cars", removed));
}

std::optional<ToolResult> CustomerTools::run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount)
{
    for (const auto& kind : k_kinds)
    {
        if (id == kind.id)
        {
            return spawn(ctx, kind.type, kind.what, core::spawn_count(amount, k_most_at_once));
        }
    }
    if (id == "cust:rush")
    {
        return rush(ctx, amount);
    }
    if (id == "cust:walkin")
    {
        return walk_in(ctx, amount);
    }
    if (id == "cust:vip")
    {
        return controller_cheat(ctx, STR("Cheat_SpawnVIPCustomer"), "Spawned the VIP customer");
    }
    if (id == "cust:bus")
    {
        return controller_cheat(ctx, STR("Cheat_SpawnPartyBus"), "Spawned the party bus");
    }
    if (id == "cust:tow")
    {
        return controller_cheat(ctx, STR("Cheat_SpawnTowTruck"), "Spawned the tow truck");
    }
    if (id == "cust:home")
    {
        return send_home(ctx);
    }
    if (id == "cust:clear")
    {
        return remove_all(ctx);
    }
    return std::nullopt;
}

} // namespace gsscoop::game
