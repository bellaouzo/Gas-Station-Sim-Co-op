#include "BeltClear.h"

#include "CashRegister.h"
#include "CheckoutLayout.h"
#include "core/sync/BeltStall.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/RawTypes.h"
#include "game/items/ItemShare.h"

#include <algorithm>
#include <format>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/FMemory.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;
using namespace cash;

// ACashShop
const ArrayLayout k_items_to_scan{L"ItemsToScan", sizeof(void*)};
const ArrayLayout k_gamepad_zones{L"ItemsToScanGamepadZones", sizeof(std::int32_t)};
const ArrayLayout k_gamepad_starts{L"ItemsToScanGamepadStartingPos", sizeof(core::Vec3)};
const Prop<UObject*> k_item_held{L"ItemBeingHeld", Miss::Quiet};
const Prop<float> k_min_distance{L"MinDistanceBetweenProducts", Miss::Quiet};

// The game's box is the product's mesh bounds plus MinDistanceBetweenProducts; this stands in for the
// bounds of the larger products.
constexpr float k_product_half_size = 15.f;
// EObjectTypeQuery 7, the first custom object channel: "Interactable" in the game's DefaultEngine.ini.
std::uint8_t k_interactable = 6;

UObject* find(const wchar_t* path)
{
    return find_object_as<UObject>(path);
}

std::vector<UObject*> actors_in(const RawArray* a)
{
    std::vector<UObject*> out;
    for (std::int32_t i = 0; a && a->data && i < a->num && i < 256; ++i)
    {
        out.push_back(reinterpret_cast<UObject* const*>(a->data)[i]);
    }
    return out;
}

std::vector<core::Vec3> spawn_points(UObject* station)
{
    static UObject* cls = find(STR("/Script/GSS2.ConveyorBeltSpawnLocComp"));
    std::vector<core::Vec3> out;
    FunctionCall get(station, STR("K2_GetComponentsByClass"));
    if (!cls || !get.set<UObject*>("ComponentClass", cls) || !get.invoke())
    {
        return out;
    }
    const RawArray found = get.get<RawArray>("ReturnValue").value_or(RawArray{});
    for (UObject* point : actors_in(&found))
    {
        FunctionCall at(point, STR("K2_GetComponentLocation"));
        if (point && at.invoke())
        {
            out.push_back(at.get<core::Vec3>("ReturnValue").value_or(core::Vec3{}));
        }
    }
    return out;
}

// The actors on the Interactable channel inside a box at the point, as the game's spawn check sees them.
std::vector<UObject*> overlapping(UObject* station, const core::Vec3& at, float half)
{
    static UObject* library = find(STR("/Script/Engine.Default__KismetSystemLibrary"));
    FunctionCall box(library, STR("BoxOverlapActors"));
    const RawArray types{&k_interactable, 1, 1};
    if (!library || !box.set<UObject*>("WorldContextObject", station) || !box.set<core::Vec3>("BoxPos", at) ||
        !box.set<core::Vec3>("BoxExtent", core::Vec3{half, half, half}) || !box.set<RawArray>("ObjectTypes", types) ||
        !box.set<UObject*>("ActorClassFilter", nullptr) || !box.set<RawArray>("ActorsToIgnore", RawArray{}) ||
        !box.invoke())
    {
        return {};
    }
    const RawArray found = box.get<RawArray>("OutActors").value_or(RawArray{});
    std::vector<UObject*> out = actors_in(&found);
    if (found.data && GMalloc && *GMalloc)
    {
        (*GMalloc)->Free(found.data);
    }
    return out;
}

UObject* attach_parent(UObject* actor)
{
    FunctionCall parent(actor, STR("GetAttachParentActor"));
    return parent.invoke() ? parent.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
}

std::string describe(UObject* actor, const core::SpawnBlocker& b, bool removed)
{
    const core::Vec3 at = actor_location(actor);
    UObject* owner = b.product ? k_owner_character.object(actor) : nullptr;
    return std::format("{} {} at ({:.0f}, {:.0f}, {:.0f}){}{}{}{}{}", class_name(actor), narrow(actor->GetName()), at.x,
                       at.y, at.z, owner ? ", owner " + narrow(owner->GetName()) : "",
                       b.in_checkout ? ", in this checkout" : "", b.held ? ", held" : "",
                       b.shared ? ", shared item" : "", removed ? ", removed" : "");
}

void destroy(UObject* actor)
{
    FunctionCall(actor, STR("K2_DestroyActor")).invoke();
}

} // namespace

SpawnPointReport clear_spawn_points(UObject* station, const ItemShare& items)
{
    SpawnPointReport report;
    if (!station)
    {
        return report;
    }
    std::vector<UObject*> in_checkout = actors_in(k_spawned_actors.array(station));
    for (UObject* a : actors_in(k_items_to_scan.array(station)))
    {
        in_checkout.push_back(a);
    }
    const RawArray bag = k_products_in_bag.get(station).value_or(RawArray{});
    for (UObject* a : actors_in(&bag))
    {
        in_checkout.push_back(a);
    }
    UObject* held = k_item_held.get(station).value_or(nullptr);
    const float half = k_min_distance.get(station).value_or(10.f) + k_product_half_size;
    const std::vector<core::Vec3> points = spawn_points(station);
    std::vector<UObject*> seen;
    for (const core::Vec3& point : points)
    {
        for (UObject* actor : overlapping(station, point, half))
        {
            if (actor == station || !live_actor(actor) || is_a(actor, STR("DecorationBase")) ||
                std::ranges::find(seen, actor) != seen.end())
            {
                continue;
            }
            seen.push_back(actor);
            core::SpawnBlocker b;
            b.product = is_a(actor, STR("Product"));
            b.in_checkout = std::ranges::find(in_checkout, actor) != in_checkout.end();
            b.held = actor == held || attach_parent(actor) != nullptr;
            b.shared = items.shared(actor);
            const bool remove = core::loose_product(b);
            report.found += (report.found.empty() ? "" : "; ") + describe(actor, b, remove);
            if (remove)
            {
                destroy(actor);
                ++report.removed;
            }
        }
    }
    if (report.found.empty())
    {
        report.found = std::format("nothing at {} spawn point(s)", points.size());
    }
    return report;
}

std::int32_t clear_leftovers(UObject* station)
{
    if (!station || minigame_active(station))
    {
        return 0;
    }
    std::int32_t destroyed = 0;
    RawArray* bag = static_cast<RawArray*>(k_products_in_bag.address(station));
    for (RawArray* list : {k_spawned_actors.array(station), bag})
    {
        for (UObject* actor : actors_in(list))
        {
            if (live_actor(actor))
            {
                destroy(actor);
                ++destroyed;
            }
        }
        if (list)
        {
            list->num = 0;
        }
    }
    // The gamepad lists run in step with ItemsToScan.
    for (const ArrayLayout* layout : {&k_items_to_scan, &k_gamepad_zones, &k_gamepad_starts})
    {
        if (RawArray* list = layout->array(station))
        {
            list->num = 0;
        }
    }
    return destroyed;
}

} // namespace gsscoop::game
