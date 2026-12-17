#include "WatchReads.h"

#include "CashRegister.h"
#include "CheckoutLayout.h"
#include "core/protocol/WatchMessages.h"
#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Prop.h"
#include "StationQueue.h"
#include "StationUse.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <Unreal/FWeakObjectPtr.hpp>
#include <Unreal/UObject.hpp>
#include <vector>

namespace gsscoop::game::watch
{
namespace
{

using namespace RC::Unreal;

// TArray<AActor*> on ACashShop: products waiting to be grabbed, and the ones put in the bag.
const ArrayLayout k_items_to_scan{L"ItemsToScan", sizeof(void*)};
const ArrayLayout k_bag{L"ProductsInBag", sizeof(void*)};
const Prop<UObject*> k_item_held{L"ItemBeingHeld"};
// CashShop_BP_C's belt scroll speed, set through OnCashSpeedChanged whenever the belt starts or stops.
const Prop<float> k_belt_speed{L"SpeedMaterial", Miss::Quiet};

// FWayPoint on AInteractableActor: the worker it's for and the arrow they walk to.
struct RawWayPoint
{
    UObject* character;
    UObject* arrow;
};
static_assert(sizeof(RawWayPoint) == 0x10);
const Prop<RawWayPoint> k_worker_point{L"EmployeeeWayPoint", Miss::Quiet};

// FuelMiniGame_C
const Prop<float> k_fill_litres{L"CurrentFuel"};
const Prop<float> k_fill_target{L"TargetFuel"};
const Prop<UObject*> k_fill_pump{L"FuelStation"};
const Prop<bool> k_fill_done{L"FinishedMinigame"};

const LayoutTable k_layout{
    "watching checkouts",
    {
        {L"/Script/GSS2.CashShop",
         {&cash::k_spawned_actors, &k_items_to_scan, &k_bag, &k_item_held, &cash::k_minigame_active,
          &cash::k_minigame_products, &cash::k_minigame_scanned, &cash::k_minigame_failed}},
        {L"/Game/Blueprints/Widgets/MiniGames/FuelMiniGame.FuelMiniGame_C",
         {&k_fill_litres, &k_fill_target, &k_fill_pump, &k_fill_done}},
    }};

void add_actors(UObject* station, const ArrayLayout& layout, std::vector<UObject*>& out)
{
    const RawArray* a = layout.array(station);
    if (!a || !a->data || a->num <= 0 || a->num > 512)
    {
        return;
    }
    for (std::int32_t i = 0; i < a->num; ++i)
    {
        UObject* obj = *reinterpret_cast<UObject**>(layout.entry(*a, i));
        if (live_actor(obj) && std::find(out.begin(), out.end(), obj) == out.end())
        {
            out.push_back(obj);
        }
    }
}

std::uint16_t count_of(UObject* station, const Prop<std::int32_t>& prop)
{
    const std::int32_t n = prop.get(station).value_or(0);
    return static_cast<std::uint16_t>(std::clamp<std::int32_t>(n, 0, core::k_max_checkout_count));
}

float scale_of(UObject* actor)
{
    FunctionCall get(actor, STR("GetActorScale3D"));
    const auto scale = get.invoke() ? get.get<core::Vec3>("ReturnValue") : std::nullopt;
    const float s = scale ? scale->x : 1.f;
    return std::isfinite(s) && s > 0.f && s <= 100.f ? s : 1.f;
}

// A product's class and scale only go out when it first shows, so each actor is asked once.
struct Product
{
    FWeakObjectPtr actor;
    std::string path;
    float scale{1.f};
    std::uint32_t pass{};
};
std::unordered_map<core::EntityHandle, Product> g_products;
std::uint32_t g_pass = 0;

const Product& product_of(UObject* actor)
{
    Product& p = g_products[handle_of(actor)];
    if (p.actor.Get() != actor)
    {
        p = Product{FWeakObjectPtr(actor), class_path(actor), scale_of(actor)};
    }
    p.pass = g_pass;
    return p;
}

core::RegisterReading read_one(core::NetId id, UObject* station)
{
    ++g_pass;
    core::RegisterReading reading;
    reading.station = id;
    reading.counters = {count_of(station, cash::k_minigame_products), count_of(station, cash::k_minigame_scanned),
                        count_of(station, cash::k_minigame_failed)};
    reading.counters.belt = k_belt_speed.get(station).value_or(0.f) > 0.f;
    std::vector<UObject*> bagged;
    add_actors(station, k_bag, bagged);
    std::vector<UObject*> actors = bagged;
    add_actors(station, cash::k_spawned_actors, actors);
    add_actors(station, k_items_to_scan, actors);
    UObject* held = k_item_held.object(station);
    if (live_actor(held) && std::find(actors.begin(), actors.end(), held) == actors.end())
    {
        actors.push_back(held);
    }
    for (UObject* actor : actors)
    {
        if (reading.items.size() >= core::k_max_belt_items)
        {
            break;
        }
        core::BeltReading item;
        const Product& product = product_of(actor);
        item.key = handle_of(actor);
        item.product = product.path;
        item.scale = product.scale;
        read_pose(actor, item.pos, item.rot);
        item.flags = static_cast<std::uint8_t>(
            (actor == held ? core::k_belt_held : 0) |
            (std::find(bagged.begin(), bagged.end(), actor) != bagged.end() ? core::k_belt_bagged : 0) |
            (actor_hidden(actor) ? core::k_belt_hidden : 0));
        reading.items.push_back(std::move(item));
    }
    std::erase_if(g_products, [](const auto& entry) { return entry.second.pass != g_pass; });
    return reading;
}

} // namespace

std::optional<core::Vec3> worker_spot(UObject* station)
{
    const auto point = k_worker_point.get(station);
    UObject* arrow = point ? point->arrow : nullptr;
    if (!arrow || arrow->IsUnreachable() || !is_a(arrow, L"SceneComponent"))
    {
        return std::nullopt;
    }
    FunctionCall call(arrow, STR("K2_GetComponentLocation"));
    return call.invoke() ? call.get<core::Vec3>("ReturnValue") : std::nullopt;
}

bool check_layout()
{
    return game::check_layout(cash::k_system, k_layout);
}

std::optional<core::RegisterReading> read_register(const EntityRegistry& entities)
{
    for (const auto& [id, station] : cash::registers(entities))
    {
        if (cash::minigame_active(station))
        {
            return read_one(id, station);
        }
    }
    g_products.clear();
    return std::nullopt;
}

std::optional<core::FuelFeed::Fill> FillReader::read(const EntityRegistry& entities, UObject* pawn, double now)
{
    if (!pawn)
    {
        return std::nullopt;
    }
    for (const auto& [id, pump] : stations_of(entities, STR("/Script/GSS2.FuelStation")))
    {
        if (nozzle_user(pump) != pawn)
        {
            continue;
        }
        UObject* fill = m_fill.Get();
        if (!fill || k_fill_pump.object(fill) != pump || k_fill_done.get(fill).value_or(true))
        {
            // Looking for the widget walks every object, so not every read while the nozzle is in hand.
            if (now < m_search_at)
            {
                return std::nullopt;
            }
            m_search_at = now + 0.5;
            fill = running_fill(pump);
            m_fill = fill ? FWeakObjectPtr(fill) : FWeakObjectPtr();
        }
        if (!fill)
        {
            return std::nullopt; // the nozzle is still in hand
        }
        return core::FuelFeed::Fill{id, k_fill_litres.get(fill).value_or(0.f), k_fill_target.get(fill).value_or(0.f)};
    }
    m_fill = FWeakObjectPtr();
    return std::nullopt;
}

} // namespace gsscoop::game::watch
