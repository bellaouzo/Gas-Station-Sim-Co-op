#include "WallLayout.h"

#include "game/engine/Log.h"

#include <cstddef>
#include <string_view>

namespace gsscoop::game::wall
{

using RC::Unreal::UObject;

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

} // namespace gsscoop::game::wall
