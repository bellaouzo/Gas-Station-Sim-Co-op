#include "Walls.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"

#include <algorithm>
#include <cstring>
#include <format>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// FWallMaterialStruct (GSS2.hpp): DynamicMaterial at 0, CurrentDurability 0x8, MaxDurability 0xC,
// WallSide 0x10, CurrentColour 0x14, ColorType 0x24; 0x28 per entry.
constexpr std::size_t k_current_offset = 0x8;
constexpr std::size_t k_max_offset = 0xC;
constexpr std::size_t k_side_offset = 0x10;
constexpr std::size_t k_colour_offset = 0x14;
constexpr std::size_t k_type_offset = 0x24;
constexpr std::size_t k_max_path = 200;
constexpr std::int32_t k_max_entries = 8;

struct RawLinearColor
{
    float r, g, b, a;
};

// FSoftObjectPath: FName AssetPathName, then FString SubPathString.
struct RawSoftPath
{
    std::uint8_t asset_path[8];
    void* sub_path_data;
    std::int32_t sub_path_num;
    std::int32_t sub_path_max;
};
static_assert(sizeof(RawSoftPath) == 0x18);

const ArrayLayout k_materials{L"DynamicMaterials",
                              0x28,
                              {{L"DynamicMaterial", 0x0, 8},
                               {L"CurrentDurability", k_current_offset, 4},
                               {L"MaxDurability", k_max_offset, 4},
                               {L"WallSide", k_side_offset, 1},
                               {L"CurrentColour", k_colour_offset, sizeof(RawLinearColor)},
                               {L"ColorType", k_type_offset, 1}}};
const Prop<RawSoftPath> k_wallpaper{L"MaterialWallpaper"};
const LayoutTable k_layout{"wall paint", {{L"/Script/GSS2.CustomizationHousePart", {&k_materials, &k_wallpaper}}}};

RawArray* materials(UObject* wall)
{
    return k_materials.array(wall);
}

std::uint8_t* entry_for(UObject* wall, std::uint8_t side)
{
    RawArray* arr = materials(wall);
    if (!arr || !arr->data || arr->num <= 0 || arr->num > k_max_entries)
    {
        return nullptr;
    }
    for (std::int32_t i = 0; i < arr->num; ++i)
    {
        std::uint8_t* entry = k_materials.entry(*arr, i);
        if (entry[k_side_offset] == side)
        {
            return entry;
        }
    }
    return nullptr;
}

std::string wallpaper_field(UObject* wall)
{
    const RawSoftPath* soft = k_wallpaper.ptr(wall);
    if (!soft)
    {
        return {};
    }
    FName name;
    std::memcpy(&name, soft->asset_path, sizeof(name));
    const std::string path = narrow(name.ToString());
    return path == "None" ? std::string() : path;
}

// The side's own material shows what is on it; the wall's MaterialWallpaper is only a fallback.
std::string wallpaper_path(UObject* wall, const std::uint8_t* entry)
{
    UObject* mid = nullptr;
    std::memcpy(&mid, entry, sizeof(mid));
    UObject* parent = mid && !mid->IsUnreachable() ? field_object(mid, STR("Parent")) : nullptr;
    std::string path = parent ? narrow(parent->GetPathName()) : wallpaper_field(wall);
    return path.size() <= k_max_path && path.starts_with("/") ? path : std::string();
}

void write_wallpaper_field(UObject* wall, const std::string& path)
{
    RawSoftPath* soft = k_wallpaper.ptr(wall);
    if (!soft || soft->sub_path_num > 0)
    {
        return;
    }
    const std::wstring wide = widen(path);
    const FName name(wide.c_str(), FNAME_Add);
    std::memcpy(soft->asset_path, &name, sizeof(name));
}

void write_entry(std::uint8_t* entry, const core::WallPaint& paint)
{
    const RawLinearColor colour{paint.r, paint.g, paint.b, paint.a};
    std::memcpy(entry + k_current_offset, &paint.current, sizeof(float));
    std::memcpy(entry + k_max_offset, &paint.max, sizeof(float));
    std::memcpy(entry + k_colour_offset, &colour, sizeof(colour));
    entry[k_type_offset] = paint.type;
}

std::uint8_t to_byte(float v)
{
    return static_cast<std::uint8_t>(std::clamp(v, 0.f, 1.f) * 255.f + 0.5f);
}

} // namespace

bool check_wall_layout(std::string_view system)
{
    return check_layout(system, k_layout);
}

bool is_wall(UObject* actor)
{
    return actor && is_a(actor, L"CustomizationHousePart");
}

std::string wall_side_name(std::uint8_t side)
{
    return side == 0 ? "front" : side == 1 ? "back" : std::format("side {}", side);
}

std::string paint_text(const core::WallPaint& paint)
{
    const auto durability = std::format("{:.0f}/{:.0f}", paint.current, paint.max);
    if (paint.type == core::k_wallpaper_type)
    {
        const auto dot = paint.wallpaper.rfind('.');
        return std::format("wallpaper {} {}",
                           dot == std::string::npos ? paint.wallpaper : paint.wallpaper.substr(dot + 1), durability);
    }
    return std::format("{} #{:02X}{:02X}{:02X} {}", paint.type == 1 ? "metallic" : "paint", to_byte(paint.r),
                       to_byte(paint.g), to_byte(paint.b), durability);
}

std::vector<std::pair<std::uint8_t, core::WallPaint>> wall_paint(UObject* wall)
{
    std::vector<std::pair<std::uint8_t, core::WallPaint>> out;
    const RawArray* arr = materials(wall);
    if (!arr || !arr->data || arr->num <= 0 || arr->num > k_max_entries)
    {
        return out;
    }
    for (std::int32_t i = 0; i < arr->num; ++i)
    {
        const std::uint8_t* entry = k_materials.entry(*arr, i);
        const std::uint8_t side = entry[k_side_offset];
        core::WallPaint paint;
        RawLinearColor colour{};
        std::memcpy(&paint.current, entry + k_current_offset, sizeof(float));
        std::memcpy(&paint.max, entry + k_max_offset, sizeof(float));
        std::memcpy(&colour, entry + k_colour_offset, sizeof(colour));
        paint.r = colour.r;
        paint.g = colour.g;
        paint.b = colour.b;
        paint.a = colour.a;
        paint.type = entry[k_type_offset];
        if (paint.type == core::k_wallpaper_type)
        {
            paint.wallpaper = wallpaper_path(wall, entry);
        }
        if (side < core::k_wall_sides && paint.valid())
        {
            out.emplace_back(side, std::move(paint));
        }
    }
    return out;
}

WallPaintImage wall_paint_image(UObject* wall)
{
    WallPaintImage image;
    const RawArray* arr = materials(wall);
    if (!arr || !arr->data || arr->num <= 0 || arr->num > k_max_entries)
    {
        return image;
    }
    const auto put = [&image](const void* from, std::size_t size) {
        std::memcpy(image.bytes.data() + image.size, from, size);
        image.size += size;
    };
    for (std::int32_t i = 0; i < arr->num; ++i)
    {
        const std::uint8_t* entry = k_materials.entry(*arr, i);
        put(entry, k_materials.stride());
        if (entry[k_type_offset] == core::k_wallpaper_type)
        {
            // The wallpaper's path comes from the side's material, which can change under the same entry.
            UObject* mid = nullptr;
            std::memcpy(&mid, entry, sizeof(mid));
            const UObject* parent = mid && !mid->IsUnreachable() ? field_object(mid, STR("Parent")) : nullptr;
            put(&parent, sizeof(parent));
        }
    }
    if (const RawSoftPath* soft = k_wallpaper.ptr(wall))
    {
        put(soft->asset_path, sizeof(soft->asset_path));
    }
    return image;
}

bool paint_wall(UObject* wall, std::uint8_t side, const core::WallPaint& paint)
{
    std::uint8_t* entry = entry_for(wall, side);
    if (!entry)
    {
        return false;
    }
    UObject* wallpaper = nullptr;
    if (paint.type == core::k_wallpaper_type)
    {
        wallpaper = paint.wallpaper.starts_with("/") ? find_or_load_object(paint.wallpaper) : nullptr;
        if (!wallpaper || !is_a(wallpaper, L"MaterialInstance"))
        {
            return false;
        }
    }
    // The final durability goes in first, so a redraw starts from the finished coat.
    write_entry(entry, paint);
    FunctionCall load(wall, STR("LoadWallColor"));
    const bool called = load.set<std::uint8_t>("CheckWallSide", side) &&
                        load.set<float>("NewCurrentDurability", paint.current) &&
                        load.set<float>("NewMaxDurability", paint.max) &&
                        load.set<RawLinearColor>("NewColour", RawLinearColor{paint.r, paint.g, paint.b, paint.a}) &&
                        load.set<std::uint8_t>("ColorType", paint.type) &&
                        load.set<UObject*>("WallpaperInstance", wallpaper) && load.invoke();
    // The call may have rebuilt the array, so look the entry up again.
    if (std::uint8_t* again = entry_for(wall, side))
    {
        write_entry(again, paint);
    }
    if (wallpaper)
    {
        write_wallpaper_field(wall, paint.wallpaper);
    }
    return called;
}

std::vector<UObject*> walls_being_painted()
{
    std::vector<UObject*> found;
    find_all_of(STR("CameraSnapPoint_C"), found);
    std::vector<UObject*> out;
    for (UObject* snap : found)
    {
        if (!live_actor(snap))
        {
            continue;
        }
        if (UObject* wall = field_object(snap, STR("TargetCustomizationPart")); is_wall(wall))
        {
            out.push_back(wall);
        }
    }
    return out;
}

} // namespace gsscoop::game
