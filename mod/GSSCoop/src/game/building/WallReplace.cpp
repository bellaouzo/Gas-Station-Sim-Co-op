// WallParts::replace: putting another part in a wall's place through the game's own save loading.
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"
#include "WallLayout.h"
#include "WallParts.h"

#include <cstdint>
#include <cstring>
#include <format>
#include <Unreal/AActor.hpp>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;
using namespace wall;

RawString string_of(const std::wstring& text)
{
    if (text.empty())
    {
        return RawString{};
    }
    const auto num = static_cast<std::int32_t>(text.size() + 1);
    return RawString{text.c_str(), num, num};
}

RawSoftPath soft_path_of(const std::string& path)
{
    RawSoftPath soft{};
    if (!path.empty())
    {
        const std::wstring wide = widen(path);
        const FName name(wide.c_str(), FNAME_Add);
        std::memcpy(soft.asset_path, &name, sizeof(name));
    }
    return soft;
}

RawSavedSide saved_side(const core::WallLook& look, std::uint8_t side)
{
    RawSavedSide out{};
    out.side = side;
    for (const auto& s : look.sides)
    {
        if (s.side == side)
        {
            out.current = s.paint.current;
            out.max = s.paint.max;
            out.colour[0] = s.paint.r;
            out.colour[1] = s.paint.g;
            out.colour[2] = s.paint.b;
            out.colour[3] = s.paint.a;
            out.type = s.paint.type;
        }
    }
    return out;
}

std::string wallpaper_of(const core::WallLook& look)
{
    for (const auto& s : look.sides)
    {
        if (s.paint.type == core::k_wallpaper_type && !s.paint.wallpaper.empty())
        {
            return s.paint.wallpaper;
        }
    }
    return {};
}

bool loads_as(const std::string& path, const wchar_t* class_name)
{
    if (path.empty())
    {
        return true;
    }
    UObject* obj = find_or_load_object(path);
    return obj && is_a(obj, class_name);
}

UObject* wall_in(const std::string& slot)
{
    std::vector<UObject*> found;
    find_all_of(STR("CustomizationHousePart"), found);
    for (UObject* wall : found)
    {
        if (live_actor(wall) && read_string(k_original_path.ptr(wall)) == slot)
        {
            return wall;
        }
    }
    return nullptr;
}

void destroy_decals(UObject* wall)
{
    const RawArray* decals = k_decals.ptr(wall);
    if (!decals || !decals->data || decals->num <= 0)
    {
        return;
    }
    std::vector<FWeakObjectPtr> weak;
    for (std::int32_t i = 0; i < decals->num; ++i)
    {
        UObject* decal = nullptr;
        std::memcpy(&decal, decals->data + static_cast<std::size_t>(i) * sizeof(UObject*), sizeof(decal));
        weak.emplace_back(decal);
    }
    for (FWeakObjectPtr& w : weak)
    {
        if (live_actor(w.Get()))
        {
            destroy_actor(w);
        }
    }
}

} // namespace

bool WallParts::replace(UObject* wall, const std::string& slot, const core::WallLook& look, std::string& why)
{
    UObject* cls = find_or_load_object(look.part_class);
    auto* base = find_object_as<UClass>(STR("/Script/GSS2.CustomizationHousePart"));
    if (!cls || !base || !cls->IsA<UClass>() || !static_cast<UClass*>(cls)->IsChildOf(base))
    {
        why = "its class can't be loaded here";
        return false;
    }
    if (!loads_as(look.mesh, L"StaticMesh"))
    {
        why = std::format("its mesh {} can't be loaded here", look.mesh);
        return false;
    }
    // A material that won't load leaves the mesh's own, rather than no part at all.
    std::string material0 = look.material0;
    std::string material1 = look.material1;
    for (std::string* material : {&material0, &material1})
    {
        if (!loads_as(*material, L"MaterialInterface"))
        {
            log_warn("walls", std::format("wall {} keeps its mesh's material, as {} can't be loaded here",
                                          short_slot(slot), *material));
            material->clear();
        }
    }
    UObject* instance = find_first_of(STR("GSSGameInstance"));
    FunctionCall get(wall, STR("GetTransform"));
    const auto transform = get.invoke() ? get.get<RawTransform>("ReturnValue") : std::nullopt;
    const RawArray* tags = k_tags.ptr(wall);
    std::vector<std::uint64_t> tag_names;
    if (tags && tags->data && tags->num > 0)
    {
        tag_names.resize(static_cast<std::size_t>(tags->num));
        std::memcpy(tag_names.data(), tags->data, tag_names.size() * sizeof(std::uint64_t));
    }
    const std::wstring original = widen(slot);
    const std::wstring class_name = widen(look.part_class);
    RawSavedWall info{};
    info.front = saved_side(look, 0);
    info.back = saved_side(look, 1);
    info.original_path = string_of(original);
    info.mesh = soft_path_of(look.mesh);
    info.edited = 1;
    info.class_path = string_of(class_name);
    info.material0 = soft_path_of(material0);
    info.material1 = soft_path_of(material1);
    info.wallpaper = soft_path_of(wallpaper_of(look));
    info.change_type = k_change_type.get(wall).value_or(0);
    info.tags = RawArray{reinterpret_cast<std::uint8_t*>(tag_names.data()), static_cast<std::int32_t>(tag_names.size()),
                         static_cast<std::int32_t>(tag_names.size())};
    FunctionCall spawn(instance, STR("SpawnEditedWall"));
    if (!transform || !spawn.set<UObject*>("WallClass", cls) || !spawn.set<RawTransform>("Transform", *transform) ||
        !spawn.set<RawSavedWall>("SavedWallInfo", info) || !spawn.set<UObject*>("MoveToLevel", wall->GetOuterPrivate()))
    {
        why = "GSSGameInstance:SpawnEditedWall can't be called";
        return false;
    }
    destroy_decals(wall);
    static_cast<AActor*>(wall)->K2_DestroyActor();
    if (!spawn.invoke() || !wall_in(slot))
    {
        why = "the game made no new part";
        return false;
    }
    return true;
}

} // namespace gsscoop::game
