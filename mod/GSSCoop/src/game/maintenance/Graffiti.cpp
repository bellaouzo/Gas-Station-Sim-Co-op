#include "Graffiti.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// Walls are metres apart, so the same wall on another machine is well inside this.
constexpr float k_wall_match_cm = 50.f;

struct RawColour
{
    float r, g, b, a;
};

// DenisDecal_C (AInteractableDecal)
const Prop<std::int32_t> k_array_index{L"ArrayIndex"};
const Prop<RawColour> k_colour{L"Wall_Colour"};
const Prop<UObject*> k_decal_component{L"DecalComponent"};
const Prop<bool> k_on_wall{L"SpawnedOnWall"};
const Prop<bool> k_fake{L"Fake"};
// its UDecalComponent
const Prop<core::Vec3> k_decal_pos{L"RelativeLocation"};
const Prop<core::Rot3> k_decal_rot{L"RelativeRotation"};
const Prop<core::Vec3> k_decal_scale{L"RelativeScale3D"};
const Prop<core::Vec3> k_decal_size{L"DecalSize"};
const Prop<std::int32_t> k_sort_order{L"SortOrder"};
const Prop<RawArray> k_wall_decals{L"InteractableDecals"}; // ACustomizationHousePart

template <class T> void read(UObject* obj, const Prop<T>& prop, T& out)
{
    if (const auto value = prop.get(obj))
    {
        out = *value;
    }
}

bool lists(UObject* wall, UObject* decal)
{
    const RawArray* decals = k_wall_decals.ptr(wall);
    if (!decals || !decals->data || decals->num <= 0 || decals->num > 10000)
    {
        return false;
    }
    const auto* entries = reinterpret_cast<UObject* const*>(decals->data);
    for (std::int32_t i = 0; i < decals->num; ++i)
    {
        if (entries[i] == decal)
        {
            return true;
        }
    }
    return false;
}

std::vector<UObject*> walls()
{
    std::vector<UObject*> found;
    find_all_of(STR("CustomizationHousePart"), found);
    std::erase_if(found, [](UObject* w) { return !live_actor(w); });
    return found;
}

float distance(const core::Vec3& a, const core::Vec3& b)
{
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
}

} // namespace

std::optional<core::LitterDecal> read_graffiti(UObject* actor)
{
    if (!actor || !is_a(actor, L"DenisDecal_C"))
    {
        return std::nullopt;
    }
    core::LitterDecal d;
    read(actor, k_array_index, d.array_index);
    RawColour colour{d.red, d.green, d.blue, d.alpha};
    read(actor, k_colour, colour);
    d.red = colour.r;
    d.green = colour.g;
    d.blue = colour.b;
    d.alpha = colour.a;
    d.on_wall = k_on_wall.get(actor).value_or(false);
    d.fake = k_fake.get(actor).value_or(false);
    if (UObject* decal = k_decal_component.object(actor))
    {
        read(decal, k_decal_pos, d.decal_pos);
        read(decal, k_decal_rot, d.decal_rot);
        read(decal, k_decal_scale, d.decal_scale);
        read(decal, k_decal_size, d.decal_size);
        read(decal, k_sort_order, d.sort_order);
    }
    if (!d.valid())
    {
        return std::nullopt; // a look the wire would refuse; the copy rolls its own
    }
    return d;
}

void find_wall(UObject* actor, core::LitterDecal& decal)
{
    for (UObject* wall : walls())
    {
        if (lists(wall, actor))
        {
            decal.has_wall = true;
            decal.wall_pos = actor_location(wall);
            return;
        }
    }
}

void set_graffiti(UObject* actor, const core::LitterDecal& d)
{
    k_array_index.set(actor, d.array_index);
    k_colour.set(actor, RawColour{d.red, d.green, d.blue, d.alpha});
    k_on_wall.set(actor, d.on_wall);
    k_fake.set(actor, d.fake);
    // The native root (OverlapBox) has already registered the component, so these show once the copy is
    // placed and scaled.
    if (UObject* decal = k_decal_component.object(actor))
    {
        k_decal_pos.set(decal, d.decal_pos);
        k_decal_rot.set(decal, d.decal_rot);
        k_decal_scale.set(decal, d.decal_scale);
        k_decal_size.set(decal, d.decal_size);
        k_sort_order.set(decal, d.sort_order);
    }
}

bool add_to_wall(UObject* actor, const core::LitterDecal& decal)
{
    if (!decal.has_wall)
    {
        return false;
    }
    UObject* best = nullptr;
    float best_d = k_wall_match_cm;
    for (UObject* wall : walls())
    {
        const float d = distance(actor_location(wall), decal.wall_pos);
        if (d <= best_d)
        {
            best = wall;
            best_d = d;
        }
    }
    if (!best)
    {
        return false;
    }
    if (lists(best, actor))
    {
        return true;
    }
    FunctionCall add(best, STR("AddDecal"));
    return add.set<UObject*>("DennisDecal", actor) && add.invoke();
}

int remove_from_walls(const std::vector<UObject*>& decals)
{
    int removed = 0;
    for (UObject* wall : walls())
    {
        RawArray* list = k_wall_decals.ptr(wall);
        if (!list || !list->data || list->num <= 0 || list->num > 10000)
        {
            continue;
        }
        auto** entries = reinterpret_cast<UObject**>(list->data);
        UObject** kept_end = std::remove_if(entries, entries + list->num, [&](UObject* e) {
            return !e || std::find(decals.begin(), decals.end(), e) != decals.end();
        });
        const auto dropped = static_cast<std::int32_t>(entries + list->num - kept_end);
        list->num -= dropped;
        removed += dropped;
    }
    return removed;
}

} // namespace gsscoop::game
