#include "MapPurchases.h"

#include "Buildings.h"
#include "Decorations.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"
#include "game/players/LocalPlayer.h"
#include "MapUnlocks.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <Unreal/Engine/UDataTable.hpp>
#include <Unreal/FText.hpp>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// FUnblockMapStruct (GSS2.hpp), the DT_Cameras row.
constexpr std::size_t k_row_size = 0x70;
constexpr std::size_t k_row_sector = 0x08; // FText
constexpr std::size_t k_row_price = 0x50;
constexpr std::size_t k_row_tag = 0x54;
constexpr std::size_t k_row_min_level = 0x5C;
constexpr std::size_t k_row_dlc = 0x60;
constexpr std::size_t k_row_camera_type = 0x61; // ECameraType
constexpr std::size_t k_row_blueprints = 0x64;
constexpr std::size_t k_row_interactable = 0x68;
// UCampersDataAsset.Campers is TArray<FCamperStruct>.
constexpr std::size_t k_camper_map = 0x28;
constexpr std::size_t k_camper_level = 0x30;
const ArrayLayout k_campers{
    L"Campers", 0x40, {{L"EmployeeHomeLevelName", k_camper_map, 8}, {L"RequiredCentralShopLevel", k_camper_level, 4}}};
const Prop<UObject*> k_player_state{L"PlayerState"};
const Prop<UObject*> k_cameras_table{L"DT_Cameras"}; // AGSSWorldSettings
const Prop<UObject*> k_campers_data{L"CampersData"};
const Prop<UObject*> k_decoration_camera{L"CurrentDecorationCamera"}; // PC_DecorationBase_WBP_C
const Prop<FName> k_current_map{L"CurrentMap"};
// EEconomyDetailedYieldType and EEconomyGeneralYieldType (GSS2_enums.hpp)
constexpr std::uint8_t k_yield_decorations = 3;
constexpr std::uint8_t k_yield_rv_camp = 33;
constexpr std::uint8_t k_general_not_relevant = 2;

FName to_name(const std::string& text)
{
    const std::wstring wide = widen(text);
    return FName(wide.c_str(), FNAME_Add);
}

std::string name_at(const std::uint8_t* p)
{
    FName name;
    std::memcpy(&name, p, sizeof(name));
    return narrow(name.ToString());
}

template <class T> T read_at(const std::uint8_t* p)
{
    T value;
    std::memcpy(&value, p, sizeof(T));
    return value;
}

bool live_widget(UObject* obj)
{
    return obj && !obj->IsUnreachable() && !obj->HasAnyInternalFlags(EInternalObjectFlags::PendingKill) &&
           !obj->HasAnyFlags(RF_ClassDefaultObject) && !obj->HasAnyFlags(RF_ArchetypeObject);
}

UObject* player_state()
{
    UObject* pc = find_local_controller();
    UObject* state = k_player_state.object(pc);
    return live_widget(state) ? state : nullptr;
}

// GSSFunctionLibrary:IsDLCEnabled
bool dlc_enabled(UObject* game_state, std::uint8_t dlc)
{
    UObject* library = find_object_as<UObject>(STR("/Script/GSS2.Default__GSSFunctionLibrary"));
    FunctionCall call(library, STR("IsDLCEnabled"));
    return call.set<UObject*>("WorldContextObject", game_state) && call.set<std::uint8_t>("DLCName", dlc) &&
           call.invoke() && call.get<bool>("ReturnValue").value_or(false);
}

} // namespace

UDataTable* MapPurchases::cameras_table(double now)
{
    UObject* settings = m_buildings.singleton(L"GSSWorldSettings", now);
    UObject* table = k_cameras_table.object(settings);
    if (!table || !is_a(table, L"DataTable"))
    {
        return nullptr;
    }
    auto* data = static_cast<UDataTable*>(table);
    UScriptStruct* row_struct = data->GetRowStruct();
    if (!row_struct || static_cast<std::size_t>(row_struct->GetPropertiesSize()) < k_row_size)
    {
        return nullptr;
    }
    return data;
}

const std::uint8_t* MapPurchases::find_row(const std::string& map, double now)
{
    UDataTable* data = cameras_table(now);
    if (!data)
    {
        return nullptr;
    }
    const FName key = to_name(map);
    for (const auto& pair : data->GetRowMap())
    {
        if (pair.Key == key)
        {
            return pair.Value;
        }
    }
    return nullptr;
}

std::optional<MapRowKind> MapPurchases::row_kind(const std::string& map, double now)
{
    const std::uint8_t* row = find_row(map, now);
    if (!row)
    {
        return std::nullopt;
    }
    return MapRowKind{narrow(reinterpret_cast<const FText*>(row + k_row_sector)->ToString()), row[k_row_camera_type],
                      row[k_row_interactable] != 0};
}

std::vector<core::DecorationRow> MapPurchases::decoration_rows(double now)
{
    std::vector<core::DecorationRow> out;
    UDataTable* data = cameras_table(now);
    UObject* gs = m_buildings.game_state(now);
    if (!data || !gs)
    {
        return out;
    }
    const auto owned = MapUnlocks::unlocked(gs);
    const auto hidden = Decorations::hidden(gs);
    std::map<std::uint8_t, bool> dlcs;
    for (const auto& pair : data->GetRowMap())
    {
        const std::uint8_t* row = pair.Value;
        core::DecorationRow r{narrow(pair.Key.ToString()), row[k_row_camera_type], row[k_row_interactable] != 0};
        const std::uint8_t dlc = row[k_row_dlc];
        if (!dlcs.contains(dlc))
        {
            dlcs[dlc] = dlc_enabled(gs, dlc);
        }
        r.dlc_enabled = dlcs[dlc];
        r.owned = std::find(owned.begin(), owned.end(), r.map) != owned.end() ||
                  std::find(hidden.begin(), hidden.end(), r.map) != hidden.end();
        out.push_back(std::move(r));
    }
    return out;
}

bool MapPurchases::read_row(core::MapOffer& offer, double now)
{
    const std::uint8_t* row = find_row(offer.map, now);
    if (!row)
    {
        return false;
    }
    offer.has_row = true;
    offer.price = read_at<float>(row + k_row_price);
    offer.min_level = read_at<std::int32_t>(row + k_row_min_level);
    offer.blueprints = read_at<std::int32_t>(row + k_row_blueprints);
    offer.unlocked = unlocked(name_at(row + k_row_tag), row[k_row_dlc], now);
    return true;
}

bool MapPurchases::unlocked(const std::string& tag, std::uint8_t dlc, double now)
{
    return gameplay_unlocked(m_buildings.singleton(L"ActionManagerSubsystem", now), m_buildings.game_state(now), tag,
                             dlc);
}

bool gameplay_unlocked(UObject* action_manager, UObject* game_state, const std::string& tag, std::uint8_t dlc)
{
    if (!tag.empty() && tag != "None")
    {
        FunctionCall call(action_manager, STR("IsGameplayStuffUnlocked"));
        if (!call.set<FName>("GameplayStuffTag", to_name(tag)) || !call.invoke() ||
            !call.get<bool>("ReturnValue").value_or(false))
        {
            return false;
        }
    }
    return dlc == 0 || dlc_enabled(game_state, dlc);
}

core::MapOffer MapPurchases::offer(const std::string& map, double now)
{
    core::MapOffer out;
    out.map = map;
    if (UObject* gs = m_buildings.game_state(now))
    {
        const auto owned = MapUnlocks::unlocked(gs);
        const auto hidden = Decorations::hidden(gs);
        out.owned = std::find(owned.begin(), owned.end(), map) != owned.end() ||
                    std::find(hidden.begin(), hidden.end(), map) != hidden.end();
    }
    read_row(out, now);
    return out;
}

core::MapOffer MapPurchases::decoration(UObject* camera, double now)
{
    FunctionCall call(camera, STR("GetNextDecorationMapToUnlock"));
    if (!call.invoke() || call.get<bool>("bIsMaxUpgraded").value_or(true))
    {
        return {};
    }
    const auto next = call.get<FName>("MapDisplayName");
    const std::string map = next ? narrow(next->ToString()) : std::string();
    if (map.empty() || map == "None")
    {
        return {};
    }
    core::MapOffer out = offer(map, now);
    out.min_level = std::max(out.min_level, call.get<std::int32_t>("MinGasStationLvLToUnblock").value_or(0));
    return out;
}

core::MapOffer MapPurchases::camper(const std::string& map, double now)
{
    core::MapOffer out = offer(map, now);
    out.next = false;
    UObject* settings = m_buildings.singleton(L"GSSWorldSettings", now);
    const RawArray* campers = k_campers.array(k_campers_data.object(settings));
    if (!campers || !campers->data || campers->num <= 0 || campers->num > 64)
    {
        return out;
    }
    for (std::int32_t i = 0; i < campers->num; ++i)
    {
        const std::uint8_t* entry = k_campers.entry(*campers, i);
        if (name_at(entry + k_camper_map) == map)
        {
            out.next = true;
            out.min_level = std::max(out.min_level, read_at<std::int32_t>(entry + k_camper_level));
        }
    }
    return out;
}

std::int32_t MapPurchases::shop_level(double now)
{
    UObject* gs = m_buildings.game_state(now);
    return Buildings::level(gs ? actor_field(gs, STR("CentralShop")) : nullptr).value_or(0);
}

std::optional<float> MapPurchases::money()
{
    FunctionCall call(player_state(), STR("GetMoney"));
    return call.invoke() ? call.get<float>("ReturnValue") : std::nullopt;
}

bool MapPurchases::pay(float price, bool camper)
{
    FunctionCall call(player_state(), STR("AddMoney"));
    return call.set<std::uint8_t>("DetailedYieldType", camper ? k_yield_rv_camp : k_yield_decorations) &&
           call.set<float>("Quantity", 1.f) && call.set<float>("money", -price) &&
           call.set<bool>("bTrackEconomy", true) && call.set<std::uint8_t>("MoneyType", 0) &&
           call.set<std::uint8_t>("ForcedYieldType", k_general_not_relevant) && call.invoke();
}

UObject* MapPurchases::screen_camera(UObject* widget)
{
    UObject* camera = k_decoration_camera.object(widget);
    return live_actor(camera) ? camera : nullptr;
}

std::string MapPurchases::screen_camper(UObject* widget)
{
    const FName* map = k_current_map.ptr(widget);
    return map ? narrow(map->ToString()) : std::string();
}

void MapPurchases::refresh_screens()
{
    std::vector<UObject*> found;
    find_all_of(STR("PC_DecorationBase_WBP_C"), found);
    for (UObject* widget : found)
    {
        if (!live_widget(widget))
        {
            continue;
        }
        FunctionCall(widget, STR("UpdateDescription")).invoke();
        FunctionCall(widget, STR("Refresh Section Counter")).invoke();
        FunctionCall road(widget, STR("RefreshProgressRoad"));
        if (road.set<bool>("PlayAnimationYes1", false))
        {
            road.invoke();
        }
    }
    found.clear();
    find_all_of(STR("WBP_CampersStatus_C"), found);
    for (UObject* widget : found)
    {
        if (live_widget(widget))
        {
            FunctionCall(widget, STR("Refresh")).invoke();
        }
    }
}

} // namespace gsscoop::game
