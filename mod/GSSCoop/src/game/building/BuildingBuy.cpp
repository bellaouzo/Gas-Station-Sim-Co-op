// BuildingShare's decoration and camper purchases through the host.
#include "BuildingShare.h"
#include "core/protocol/ActionMessages.h"
#include "core/sync/Achievements.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/PlayerActions.h"
#include "PurchaseEvents.h"

#include <algorithm>
#include <format>
#include <limits>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "building";

constexpr const char* k_decoration_screen =
    "/Game/NewUI/PC/PcInnerTabs/DecorationCameras/PC_DecorationBase_WBP.PC_DecorationBase_WBP_C:";
constexpr const char* k_decoration_buys[] = {
    "BndEvt__PC_DecorationBase_WBP_GSSButton_103_K2Node_ComponentBoundEvent_3_OnButtonClickedEvent__"
    "DelegateSignature",
    "GamePadBuyDecoration",
};
constexpr const char* k_camper_screen = "/Game/Blueprints/Widgets/Computer/WBP_CampersStatus.WBP_CampersStatus_C:";
constexpr const char* k_camper_buys[] = {
    "BndEvt__BuyCamperButton_K2Node_ComponentBoundEvent_0_OnButtonClickedEvent__DelegateSignature",
    "GamePadBuyCamper",
};

const char* kind(bool camper)
{
    return camper ? "camper" : "decoration";
}

} // namespace

void BuildingShare::install_buys(HookRegistry& hooks)
{
    for (const char* fn : k_decoration_buys)
    {
        hooks.block(std::string(k_decoration_screen) + fn, k_system,
                    [this](HookCall& call) { return blocks_decoration(call.self()); });
    }
    for (const char* fn : k_camper_buys)
    {
        hooks.block(std::string(k_camper_screen) + fn, k_system,
                    [this](HookCall& call) { return blocks_camper(call.self()); });
    }
    m_actions.handle(core::k_action_buy_decoration,
                     [this](core::PlayerId from, core::NetId, auto args) { return on_buy(from, args, false); });
    m_actions.handle(core::k_action_buy_camper,
                     [this](core::PlayerId from, core::NetId, auto args) { return on_buy(from, args, true); });
    for (const core::ActionId action : {core::k_action_buy_decoration, core::k_action_buy_camper})
    {
        m_actions.listen(action, [this](const core::ActionAppliedMsg& a) { on_applied(a); });
    }
}

bool BuildingShare::blocks_decoration(UObject* screen)
{
    if (!m_running || m_role != core::Role::Client || !screen)
    {
        return false;
    }
    return ask_to_buy(m_purchases.decoration(MapPurchases::screen_camera(screen), m_now), false);
}

bool BuildingShare::blocks_camper(UObject* screen)
{
    if (!m_running || m_role != core::Role::Client || !screen)
    {
        return false;
    }
    return ask_to_buy(m_purchases.camper(MapPurchases::screen_camper(screen), m_now), true);
}

// Only what the host will surely accept is blocked; anything else is left to the client's own game, which
// shows its message or buys it, and a local purchase still reaches the host as action 12.
bool BuildingShare::ask_to_buy(const core::MapOffer& offer, bool camper)
{
    if (m_pending.contains(offer.map, m_now))
    {
        log_info(k_system,
                 std::format("already asked the host for {} {}; waiting for its answer", kind(camper), offer.map));
        return true;
    }
    const float money = m_purchases.money().value_or(std::numeric_limits<float>::quiet_NaN());
    core::BuyCheck check = core::check_buy(offer, m_purchases.shop_level(m_now), money);
    if (check == core::BuyCheck::Ok && !can_unlock(offer.map))
    {
        check = core::BuyCheck::Unknown;
    }
    if (check != core::BuyCheck::Ok)
    {
        log_info(k_system, std::format("{} {}: {}; this game handles the click itself", kind(camper),
                                       offer.map.empty() ? "(none)" : offer.map, core::buy_check_text(check)));
        return false;
    }
    m_pending.add(offer.map, m_now);
    const core::ActionId action = camper ? core::k_action_buy_camper : core::k_action_buy_decoration;
    m_requests.push_back(Request{action, core::k_no_entity, core::encode_name_arg(offer.map),
                                 std::format("{} {}", kind(camper), offer.map), offer.map});
    log_info(k_system, std::format("asked the host to buy {} {} for {:.0f}; nothing is paid or unlocked here",
                                   kind(camper), offer.map, offer.price));
    return true;
}

bool BuildingShare::can_unlock(const std::string& map)
{
    return MapUnlocks::camera_for(map) || m_streams.state(map, m_now);
}

std::string BuildingShare::unlock_for_host_tools(const std::string& map, double now)
{
    m_now = now;
    return unlock_map(map);
}

bool BuildingShare::can_unlock_now(const std::string& map, double now)
{
    m_now = now;
    return can_unlock(map);
}

std::string BuildingShare::unlock_map(const std::string& map)
{
    UObject* gs = !m_running || m_role == core::Role::Host ? m_buildings.game_state(m_now) : nullptr;
    UObject* camera = gs ? MapUnlocks::camera_for(map) : nullptr;
    if (!gs)
    {
        return "the game state isn't readable";
    }
    if (!camera && !m_streams.state(map, m_now))
    {
        return "no decoration camera or sublevel has that name";
    }
    if (!MapUnlocks::add(gs, map))
    {
        return "UnlockedMaps wouldn't take it";
    }
    if (camera)
    {
        m_maps.load(camera, map);
        MapUnlocks::unload_colliding(camera);
    }
    else
    {
        m_streams.apply(map, core::StreamState{true, true}, m_now);
    }
    MapUnlocks::notify(map);
    if (UObject* traffic = m_buildings.singleton(L"TrafficManagerSubsystem", m_now))
    {
        MapUnlocks::update_traffic(traffic);
    }
    m_tracker.open_window(m_now);
    return {};
}

core::ActionReply BuildingShare::on_buy(core::PlayerId from, std::span<const std::uint8_t> args, bool camper)
{
    const auto map = core::decode_name_arg(args);
    if (!map)
    {
        return {core::ActionStatus::BadArgs, {}, std::nullopt};
    }
    if (!m_running || m_role != core::Role::Host)
    {
        return {core::ActionStatus::Denied, {}, std::nullopt};
    }
    core::MapOffer offer =
        camper ? m_purchases.camper(*map, m_now) : m_purchases.decoration(MapUnlocks::camera_for(*map), m_now);
    if (offer.map != *map)
    {
        offer = m_purchases.offer(*map, m_now);
        offer.next = false;
    }
    const float money = m_purchases.money().value_or(std::numeric_limits<float>::quiet_NaN());
    std::string why;
    core::Refusal refusal = core::Refusal::Other;
    if (const auto check = core::check_buy(offer, m_purchases.shop_level(m_now), money); check != core::BuyCheck::Ok)
    {
        why = core::buy_check_text(check);
        refusal = core::refusal_of(check);
    }
    else if (!can_unlock(*map))
    {
        why = "no decoration camera or sublevel has that name";
    }
    else if (!m_purchases.pay(offer.price, camper))
    {
        why = "GSSPlayerState:AddMoney failed";
    }
    else if (why = unlock_map(*map); !why.empty())
    {
        m_purchases.pay(-offer.price, camper);
        why += "; the money was given back";
    }
    if (!why.empty())
    {
        log_warn(k_system, std::format("player {} asked to buy {} {}, but {}", from, kind(camper), *map, why));
        return {core::ActionStatus::Denied, core::encode_refusal(refusal), std::nullopt};
    }
    log_info(k_system,
             std::format("player {} bought {} {} through the host for {:.0f}", from, kind(camper), *map, offer.price));
    if (!camper)
    {
        credit_decoration_bought(from);
        const auto row = m_purchases.row_kind(*map, m_now);
        announce_map_bought(*map, row ? &*row : nullptr);
    }
    return {core::ActionStatus::Accepted, {}, core::encode_name_arg(*map)};
}

// Only the buyer's own accepted request gets here; the host's own purchases run the game's screens, which
// grant their achievements themselves.
void BuildingShare::grant_purchase(core::ActionId action, const std::string& what, const std::string& map,
                                   const std::string& achievement)
{
    if (action == core::k_action_upgrade)
    {
        m_achievements.grant(achievement, what);
    }
    else if (action == core::k_action_buy_camper)
    {
        if (const auto name = core::camper_achievement(map))
        {
            m_achievements.grant(*name, what);
        }
    }
    else if (action == core::k_action_buy_decoration)
    {
        for (const auto& name : core::decoration_achievements(map, m_purchases.decoration_rows(m_now)))
        {
            m_achievements.grant(name, what);
        }
    }
}

} // namespace gsscoop::game
