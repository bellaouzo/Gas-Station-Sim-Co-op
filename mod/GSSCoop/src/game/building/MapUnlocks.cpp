#include "MapUnlocks.h"

#include "Buildings.h"
#include "core/sync/HammerEditSync.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/PropertyText.h"
#include "game/engine/RawTypes.h"

#include <algorithm>
#include <cstring>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// AUpgradeStationCamera.UpgradingMaps is TArray<FUpgradingMap>.
constexpr std::size_t k_unload_map_name = 0x8;
const ArrayLayout k_upgrading_maps{
    L"UpgradingMaps", 0x40, {{L"Name", 0x0, 8}, {L"UnloadMapName", k_unload_map_name, 8}}};
const ArrayLayout k_unlocked_maps{L"UnlockedMaps", sizeof(FName)};
// ADecorationCamera, TArray<FDecorationMap>
const ArrayLayout k_decoration_maps{L"DecorationMaps", sizeof(FName), {{L"Name", 0x0, 8}}};
const LayoutTable k_layout{"bought maps", {{L"/Script/GSS2.GSSGameState", {&k_unlocked_maps}}}};

FName to_name(const std::string& text)
{
    const std::wstring wide = widen(text);
    return FName(wide.c_str(), FNAME_Add);
}

std::vector<UObject*> live_of(const wchar_t* class_name)
{
    std::vector<UObject*> found;
    find_all_of(class_name, found);
    std::erase_if(found, [](UObject* obj) { return !live_actor(obj); });
    return found;
}

std::string name_at(const std::uint8_t* p)
{
    FName name;
    std::memcpy(&name, p, sizeof(name));
    return narrow(name.ToString());
}

} // namespace

bool MapUnlocks::check_layout(std::string_view system)
{
    return game::check_layout(system, k_layout);
}

std::vector<std::string> MapUnlocks::unlocked(UObject* game_state)
{
    return name_array(game_state, k_unlocked_maps);
}

std::vector<std::string> MapUnlocks::bought(UObject* game_state)
{
    auto maps = unlocked(game_state);
    std::erase_if(maps, [](const std::string& map) { return core::is_roof_level(map); });
    return maps;
}

bool MapUnlocks::add(UObject* game_state, const std::string& map)
{
    FProperty* prop = k_unlocked_maps.property(game_state);
    void* value = k_unlocked_maps.address(game_state);
    if (!prop || !value)
    {
        return false;
    }
    std::string text = export_text(prop, value, game_state);
    std::erase_if(text, [](char c) { return c == ' '; });
    const std::string entry = "\"" + map + "\"";
    if (text.size() < 2 || text == "()")
    {
        text = "(" + entry + ")";
    }
    else if (text.back() == ')')
    {
        text.insert(text.size() - 1, "," + entry);
    }
    else
    {
        return false;
    }
    if (!import_text(prop, value, text, game_state))
    {
        return false;
    }
    const auto now = unlocked(game_state);
    return std::find(now.begin(), now.end(), map) != now.end();
}

bool MapUnlocks::remove(UObject* game_state, const std::string& map)
{
    FProperty* prop = k_unlocked_maps.property(game_state);
    void* value = k_unlocked_maps.address(game_state);
    if (!prop || !value)
    {
        return false;
    }
    std::string text = "(";
    for (const auto& name : unlocked(game_state))
    {
        if (name != map)
        {
            text += (text.size() > 1 ? ",\"" : "\"") + name + "\"";
        }
    }
    text += ")";
    if (!import_text(prop, value, text, game_state))
    {
        return false;
    }
    const auto now = unlocked(game_state);
    return std::find(now.begin(), now.end(), map) == now.end();
}

UObject* MapUnlocks::camera_for(const std::string& map)
{
    for (UObject* camera : live_of(STR("DecorationCamera")))
    {
        const auto maps = name_array(camera, k_decoration_maps);
        if (std::find(maps.begin(), maps.end(), map) != maps.end())
        {
            return camera;
        }
    }
    return nullptr;
}

bool MapUnlocks::load(UObject* camera, const std::string& map)
{
    FunctionCall call(camera, STR("LoadDecorationLevel"));
    return call.set<FName>("LevelName", to_name(map)) && call.set<std::int32_t>("UUID", m_next_uuid++) && call.invoke();
}

bool MapUnlocks::unload_colliding(UObject* camera)
{
    FunctionCall call(camera, STR("UnloadCollidingLevels"));
    return call.invoke();
}

void MapUnlocks::notify(const std::string& map)
{
    for (UObject* door : live_of(STR("ToiletDoor_BP1_C")))
    {
        FunctionCall call(door, STR("OnMapUnlocked_Event_0"));
        if (call.set<FName>("NameMap", to_name(map)))
        {
            call.invoke();
        }
    }
}

void MapUnlocks::update_traffic(UObject* traffic_manager)
{
    FunctionCall call(traffic_manager, STR("UpdateCurrentTrafficImpact"));
    call.invoke();
}

std::vector<std::string> MapUnlocks::upgrade_camera_maps()
{
    std::vector<std::string> out;
    for (UObject* camera : live_of(STR("UpgradeStationCamera")))
    {
        const RawArray* arr = k_upgrading_maps.array(camera);
        if (!arr || !arr->data || arr->num <= 0 || arr->num > 256)
        {
            continue;
        }
        for (std::int32_t i = 0; i < arr->num; ++i)
        {
            const std::uint8_t* entry = k_upgrading_maps.entry(*arr, i);
            for (std::string name : {name_at(entry), name_at(entry + k_unload_map_name)})
            {
                if (!name.empty() && name != "None")
                {
                    out.push_back(std::move(name));
                }
            }
        }
    }
    return out;
}

} // namespace gsscoop::game
