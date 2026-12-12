#include "PurchaseEvents.h"

#include "core/sync/MapPurchase.h"
#include "game/economy/PlayerStats.h"
#include "game/economy/StatCredit.h"
#include "game/engine/Broadcast.h"
#include "game/engine/CachedObject.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/players/LocalPlayer.h"
#include "MapPurchases.h"

#include <format>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "building";
constexpr std::uint8_t k_normal_decoration = 0;  // EDecorationCameraType
constexpr std::uint8_t k_decorations_bought = 9; // EStatType::EXTERIOR_DECORATIONS_BOUGHT

std::string told_text(int told)
{
    return told < 0 ? std::string("not found") : std::format("told {} listener(s)", told);
}

} // namespace

void announce_map_bought(const std::string& map, const MapRowKind* kind)
{
    if (!kind)
    {
        return;
    }
    UObject* events = first_live_of(L"GlobalEventSubsystem");
    if (core::announces_decoration(kind->camera_type, kind->interactable))
    {
        Broadcast bought(events, L"OnDecoractionCameraBought");
        bought.set<std::uint8_t>("CameraType", k_normal_decoration);
        log_info(k_system, std::format("map {}: OnDecoractionCameraBought {}", map, told_text(bought.invoke())));
    }
    if (const auto building = core::sector_building(kind->sector))
    {
        Broadcast upgraded(events, L"OnBuildingUpgraded");
        upgraded.set<std::uint8_t>("BuildingType", *building);
        upgraded.set<std::int32_t>("NewBuildingLevel", 1);
        log_info(k_system, std::format("map {} in sector {}: OnBuildingUpgraded({}, 1) {}", map, kind->sector,
                                       int{*building}, told_text(upgraded.invoke())));
    }
}

void credit_decoration_bought(core::PlayerId player)
{
    UObject* keeper = player_stats::keeper(field_object(find_local_controller(), STR("Pawn")));
    if (!keeper)
    {
        log_warn(k_system, std::format("player {}'s decoration: no StatKeeper on the host's character; the "
                                       "decorations-bought stat isn't counted",
                                       player));
        return;
    }
    StatCreditScope credit(player);
    const bool added = credit.open() ? player_stats::add(keeper, k_decorations_bought, 1.f)
                                     : player_stats::add_held(keeper, k_decorations_bought, 1.f);
    if (!added)
    {
        log_warn(k_system, "StatKeeper:AddValue couldn't be called for a decoration");
    }
}

} // namespace gsscoop::game
