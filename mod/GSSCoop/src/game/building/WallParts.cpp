#include "WallParts.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"
#include "Walls.h"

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

struct RawString
{
    const wchar_t* data;
    std::int32_t num; // characters including the terminator
    std::int32_t max;
};
static_assert(sizeof(RawString) == 0x10);

// FSoftObjectPath: FName AssetPathName, then FString SubPathString.
struct RawSoftPath
{
    std::uint8_t asset_path[8];
    RawString sub_path;
};
static_assert(sizeof(RawSoftPath) == 0x18);

// FSavedWallMaterialStruct (GSS2.hpp), 0x20.
struct RawSavedSide
{
    float current;
    float max;
    std::uint8_t side;
    std::uint8_t pad0[3];
    float colour[4];
    std::uint8_t type;
    std::uint8_t pad1[3];
};
static_assert(sizeof(RawSavedSide) == 0x20);

// FSavedWallInfo (GSS2.hpp), 0x100. Its strings and arrays point at buffers the caller keeps; the native
// copies them and never frees these.
struct RawSavedWall
{
    RawSavedSide front;
    RawSavedSide back;
    RawString original_path;
    RawString path;
    RawArray decals;
    RawSoftPath mesh;
    std::uint8_t edited;
    std::uint8_t pad0[7];
    RawString class_path;
    RawSoftPath material0;
    RawSoftPath material1;
    RawSoftPath wallpaper;
    std::uint8_t change_type;
    std::uint8_t pad1[7];
    RawArray tags;
};
static_assert(sizeof(RawSavedWall) == 0x100);

const Prop<UObject*> k_main_mesh{L"MainMesh"};
const Prop<RawSoftPath> k_material0{L"Material0"};
const Prop<RawSoftPath> k_material1{L"Material1"};
const Prop<RawString> k_original_path{L"OriginalPathName"};
const Prop<bool> k_type_edited{L"bWallTypeEdited"};
const Prop<std::uint8_t> k_change_type{L"AvaliableStructureTypeChange"};
const Prop<RawArray> k_decals{L"InteractableDecals"};
const Prop<UObject*> k_edited_wall{L"EditedWall"};
const Prop<UObject*> k_preview_wall{L"PreviewWall"};
const Prop<UObject*> k_handle_actor{L"HandleActor"};
const Prop<RawArray> k_tags{L"Tags"};
const ArrayLayout k_saved_walls{L"SavedWalls",
                                sizeof(RawSavedWall),
                                {{L"MaterialStructFront", 0x0, sizeof(RawSavedSide)},
                                 {L"MaterialStructBack", 0x20, sizeof(RawSavedSide)},
                                 {L"OriginalPathName", 0x40, sizeof(RawString)},
                                 {L"InteractableDecals", 0x60, sizeof(RawArray)},
                                 {L"StaticMeshPath", 0x70, sizeof(RawSoftPath)},
                                 {L"bWallTypeEdited", 0x88, 1},
                                 {L"ClassPath", 0x90, sizeof(RawString)},
                                 {L"Material0Path", 0xA0, sizeof(RawSoftPath)},
                                 {L"Material1Path", 0xB8, sizeof(RawSoftPath)},
                                 {L"MaterialWallpaperPath", 0xD0, sizeof(RawSoftPath)},
                                 {L"AvaliableStructureTypeChange", 0xE8, 1},
                                 {L"Tags", 0xF0, sizeof(RawArray)}}};
const LayoutTable k_layout{
    "walls changed with the hammer",
    {{L"/Script/GSS2.CustomizationHousePart",
      {&k_main_mesh, &k_material0, &k_material1, &k_original_path, &k_type_edited, &k_change_type, &k_decals}},
     {L"/Script/GSS2.Hammer", {&k_edited_wall, &k_preview_wall}},
     {L"/Script/GSS2.GSSCharacterBase", {&k_handle_actor}},
     {L"/Script/Engine.Actor", {&k_tags}},
     {L"/Script/GSS2.GSSSaveGame", {&k_saved_walls}}}};

std::string read_string(const RawString* s)
{
    if (!s || !s->data || s->num <= 1)
    {
        return {};
    }
    return narrow(std::wstring_view(s->data, static_cast<std::size_t>(s->num - 1)));
}

std::string soft_path_text(const RawSoftPath* soft)
{
    if (!soft)
    {
        return {};
    }
    FName name;
    std::memcpy(&name, soft->asset_path, sizeof(name));
    const std::string path = narrow(name.ToString());
    return path == "None" ? std::string() : path;
}

// The path's name as a number: equal while the path is the same.
std::uint64_t soft_path_bits(const RawSoftPath* soft)
{
    std::uint64_t bits = 0;
    if (soft)
    {
        std::memcpy(&bits, soft->asset_path, sizeof(bits));
    }
    return bits;
}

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

UObject* hammer_of(UObject* pawn)
{
    UObject* held = pawn ? k_handle_actor.object(pawn) : nullptr;
    return held && is_a(held, L"Hammer") ? held : nullptr;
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

bool WallParts::check_layout(std::string_view system)
{
    return game::check_layout(system, k_layout);
}

void WallParts::clear()
{
    m_cache.clear();
    m_seen.clear();
    m_seen_versions.clear();
    m_last_edited = FWeakObjectPtr();
    m_last_slot.clear();
}

const WallParts::Cached& WallParts::describe(UObject* wall)
{
    Cached& c = m_cache[handle_of(wall)];
    if (c.weak.Get() != wall)
    {
        c.weak = FWeakObjectPtr(wall);
        c.slot = read_string(k_original_path.ptr(wall));
        if (c.slot.empty())
        {
            c.slot = narrow(wall->GetPathName());
        }
        c.changed = k_type_edited.get(wall).value_or(false);
        c.look.part_class = class_path(wall);
        c.look.mesh.clear();
        c.mesh = nullptr;
        c.material0 = ~std::uint64_t{0};
        c.material1 = ~std::uint64_t{0};
        c.version = ++m_versions;
    }
    // Scanned twice a second for every wall: the paths are only built when what they come from changed.
    UObject* component = k_main_mesh.object(wall);
    UObject* mesh = component ? field_object(component, STR("StaticMesh")) : nullptr;
    if (mesh != c.mesh)
    {
        c.mesh = mesh;
        c.look.mesh = mesh ? narrow(mesh->GetPathName()) : std::string();
        c.version = ++m_versions;
    }
    const RawSoftPath* material0 = k_material0.ptr(wall);
    if (const std::uint64_t bits = soft_path_bits(material0); bits != c.material0)
    {
        c.material0 = bits;
        c.look.material0 = soft_path_text(material0);
        c.version = ++m_versions;
    }
    const RawSoftPath* material1 = k_material1.ptr(wall);
    if (const std::uint64_t bits = soft_path_bits(material1); bits != c.material1)
    {
        c.material1 = bits;
        c.look.material1 = soft_path_text(material1);
        c.version = ++m_versions;
    }
    return c;
}

const std::vector<core::WallSeen>& WallParts::scan(UObject* pawn)
{
    std::vector<UObject*> found;
    find_all_of(STR("CustomizationHousePart"), found);
    UObject* hammer = hammer_of(pawn);
    UObject* preview = hammer ? k_preview_wall.object(hammer) : nullptr;
    std::size_t count = 0;
    for (UObject* wall : found)
    {
        if (!live_actor(wall) || wall == preview)
        {
            continue;
        }
        const Cached& c = describe(wall);
        const core::EntityHandle handle = handle_of(wall);
        if (count == m_seen.size())
        {
            m_seen.emplace_back();
            m_seen_versions.push_back(0);
        }
        // The game lists its walls in the same order from scan to scan, so most entries are already right.
        if (m_seen[count].handle != handle || m_seen_versions[count] != c.version)
        {
            m_seen[count] = core::WallSeen{c.slot, handle, c.changed, c.look};
            m_seen_versions[count] = c.version;
        }
        ++count;
    }
    m_seen.resize(count);
    m_seen_versions.resize(count);
    std::erase_if(m_cache, [](const auto& e) { return !e.second.weak.Get(); });
    return m_seen;
}

UObject* WallParts::actor(core::EntityHandle handle) const
{
    auto it = m_cache.find(handle);
    UObject* obj = it == m_cache.end() ? nullptr : it->second.weak.Get();
    return live_actor(obj) ? obj : nullptr;
}

std::optional<std::string> WallParts::edited_slot(UObject* pawn)
{
    UObject* hammer = hammer_of(pawn);
    UObject* wall = hammer ? k_edited_wall.object(hammer) : nullptr;
    if (!wall || !live_actor(wall))
    {
        return std::nullopt;
    }
    if (m_last_edited.Get() != wall)
    {
        m_last_edited = FWeakObjectPtr(wall);
        m_last_slot = describe(wall).slot;
    }
    return m_last_slot;
}

std::set<std::string> WallParts::busy(UObject* pawn)
{
    std::set<std::string> out;
    if (auto slot = edited_slot(pawn))
    {
        out.insert(std::move(*slot));
    }
    return out;
}

core::WallLook WallParts::look_with_paint(UObject* wall)
{
    core::WallLook look = describe(wall).look;
    for (auto& [side, paint] : wall_paint(wall))
    {
        look.sides.push_back(core::WallSidePaint{side, std::move(paint)});
    }
    return look;
}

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

std::string short_slot(const std::string& slot)
{
    const auto dot = slot.rfind('.');
    return dot == std::string::npos ? slot : slot.substr(dot + 1);
}

std::string part_text(const core::WallLook& look)
{
    return std::format("{} ({})", short_class_name(look.part_class), short_class_name(look.mesh));
}

} // namespace gsscoop::game
