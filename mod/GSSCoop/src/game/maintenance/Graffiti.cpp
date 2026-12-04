#include "Graffiti.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"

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

template <class T> T* field(UObject* obj, const wchar_t* name)
{
    return obj ? obj->GetValuePtrByPropertyNameInChain<T>(name) : nullptr;
}

template <class T> void read(UObject* obj, const wchar_t* name, T& out)
{
    if (const T* p = field<T>(obj, name))
    {
        out = *p;
    }
}

template <class T> void write(UObject* obj, const wchar_t* name, const T& value)
{
    if (T* p = field<T>(obj, name))
    {
        *p = value;
    }
}

bool lists(UObject* wall, UObject* decal)
{
    const auto* decals = field<RawArray>(wall, STR("InteractableDecals"));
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
    UObjectGlobals::FindAllOf(STR("CustomizationHousePart"), found);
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
    read(actor, STR("ArrayIndex"), d.array_index);
    RawColour colour{d.red, d.green, d.blue, d.alpha};
    read(actor, STR("Wall_Colour"), colour);
    d.red = colour.r;
    d.green = colour.g;
    d.blue = colour.b;
    d.alpha = colour.a;
    d.on_wall = read_bool_property(actor, STR("SpawnedOnWall")).value_or(false);
    d.fake = read_bool_property(actor, STR("Fake")).value_or(false);
    if (UObject* decal = field_object(actor, STR("DecalComponent")))
    {
        read(decal, STR("RelativeLocation"), d.decal_pos);
        read(decal, STR("RelativeRotation"), d.decal_rot);
        read(decal, STR("RelativeScale3D"), d.decal_scale);
        read(decal, STR("DecalSize"), d.decal_size);
        read(decal, STR("SortOrder"), d.sort_order);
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
    write(actor, STR("ArrayIndex"), d.array_index);
    write(actor, STR("Wall_Colour"), RawColour{d.red, d.green, d.blue, d.alpha});
    write_bool_property(actor, STR("SpawnedOnWall"), d.on_wall);
    write_bool_property(actor, STR("Fake"), d.fake);
    // The component registers in FinishSpawning, so it takes these as it starts.
    if (UObject* decal = field_object(actor, STR("DecalComponent")))
    {
        write(decal, STR("RelativeLocation"), d.decal_pos);
        write(decal, STR("RelativeRotation"), d.decal_rot);
        write(decal, STR("RelativeScale3D"), d.decal_scale);
        write(decal, STR("DecalSize"), d.decal_size);
        write(decal, STR("SortOrder"), d.sort_order);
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

} // namespace gsscoop::game
