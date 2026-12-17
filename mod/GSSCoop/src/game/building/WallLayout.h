#pragma once
// The wall, hammer and save fields WallParts reads and writes in place, and the save's wall record as the
// game lays it out. Game thread only.
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"

#include <cstdint>
#include <string>

namespace gsscoop::game::wall
{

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

extern const Prop<RC::Unreal::UObject*> k_main_mesh;
extern const Prop<RawSoftPath> k_material0;
extern const Prop<RawSoftPath> k_material1;
extern const Prop<RawString> k_original_path;
extern const Prop<bool> k_type_edited;
extern const Prop<std::uint8_t> k_change_type;
extern const Prop<RawArray> k_decals;
extern const Prop<RC::Unreal::UObject*> k_edited_wall;
extern const Prop<RC::Unreal::UObject*> k_preview_wall;
extern const Prop<RC::Unreal::UObject*> k_handle_actor;
extern const Prop<RawArray> k_tags;
extern const ArrayLayout k_saved_walls;

extern const LayoutTable k_layout;

std::string read_string(const RawString* s);

} // namespace gsscoop::game::wall
