#include "BuildingShare.h"

#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"
#include "game/mirror/MirrorTargets.h"
#include "game/PlayerActions.h"
#include "PurchaseEvents.h"

#include <algorithm>
#include <format>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "building";

// on AGSSGameState and AInteractableActor
const ArrayLayout k_maps_to_unload{L"MapsToUnload", sizeof(FName)};
const ArrayLayout k_maps_to_load{L"MapsToLoad", sizeof(FName)};
const Prop<FName> k_achievement_to_unlock{L"AchievementToUnlock"}; // BP_AdvencedTechnologyAsset_C

bool contains(const std::vector<std::string>& names, const std::string& name)
{
    return std::find(names.begin(), names.end(), name) != names.end();
}

std::string short_asset(const std::string& path)
{
    const auto dot = path.rfind('.');
    return dot == std::string::npos ? path : path.substr(dot + 1);
}

// A tech tree node by path, loaded if nothing has loaded it on this machine yet.
UObject* technology_at(const std::string& path)
{
    if (!path.starts_with("/Game/"))
    {
        return nullptr;
    }
    const std::wstring wide = widen(path);
    UObject* obj = find_object_as<UObject>(wide);
    if (!obj)
    {
        UObject* kismet = find_object_as<UObject>(STR("/Script/Engine.Default__KismetSystemLibrary"));
        FunctionCall load(kismet, STR("LoadAsset_Blocking"));
        if (load.set<RawSoftPtr>("Asset", soft_ptr(wide)) && load.invoke())
        {
            obj = load.get<UObject*>("ReturnValue").value_or(nullptr);
        }
    }
    return obj && is_a(obj, L"BP_AdvencedTechnologyAsset_C") ? obj : nullptr;
}

} // namespace

void BuildingShare::install(HookRegistry& hooks)
{
    hooks.block("/Game/UI/BuildingUpgradeCoast/BP_TechTreeManager.BP_TechTreeManager_C:TryToUnlockTechnology", k_system,
                [this](HookCall& call) { return blocks_upgrade(call.get<UObject*>("Technology").value_or(nullptr)); });
    m_actions.handle(core::k_action_upgrade,
                     [this](core::PlayerId from, core::NetId, auto args) { return on_upgrade(from, args); });
    m_actions.handle(core::k_action_building_bought, [this](core::PlayerId from, core::NetId building, auto args) {
        return on_building_bought(from, building, args);
    });
    m_actions.handle(core::k_action_map_bought,
                     [this](core::PlayerId from, core::NetId, auto args) { return on_map_bought(from, args); });
    for (const core::ActionId action :
         {core::k_action_upgrade, core::k_action_building_bought, core::k_action_map_bought})
    {
        m_actions.listen(action, [this](const core::ActionAppliedMsg& a) { on_applied(a); });
    }
    install_buys(hooks);
    install_decorations();
}

bool BuildingShare::blocks_upgrade(UObject* technology)
{
    if (!m_running || m_role != core::Role::Client || !technology)
    {
        return false;
    }
    const std::string path = narrow(technology->GetPathName());
    Request request{core::k_action_upgrade, core::k_no_entity, core::encode_name_arg(path),
                    "tech tree node " + short_asset(path)};
    if (const FName* achievement = k_achievement_to_unlock.ptr(technology))
    {
        request.achievement = narrow(achievement->ToString());
    }
    m_requests.push_back(std::move(request));
    log_info(k_system,
             std::format("asked the host to buy tech tree node {}; nothing is paid or built here", short_asset(path)));
    return true;
}

void BuildingShare::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_entities = &ctx.entities;
    m_running = true;
    MapUnlocks::check_layout(k_system);
}

void BuildingShare::stop()
{
    m_running = false;
    m_buildings.reset();
    m_streams.reset();
    m_levels.clear();
    m_unlocked.clear();
    m_tracker.clear();
    m_last_unload.reset();
    m_last_hidden.reset();
    m_camera_maps = false;
    m_follower.clear();
    m_map_follower.clear();
    m_building_ids.clear();
    m_waiting_maps.clear();
    m_waiting_states.clear();
    m_logged.clear();
    m_upgraded_at.reset();
    m_requests.clear();
    m_pending.clear();
    m_hidden.clear();
    m_toggle_requests.clear();
    m_achievements.clear();
    m_poll.reset();
    m_track.reset();
    m_send_levels.reset();
}

void BuildingShare::tick(SyncContext& ctx)
{
    poll(ctx);
    send_requests(ctx);
    send_toggles(ctx);
}

void BuildingShare::poll(SyncContext& ctx)
{
    const double now = ctx.now;
    m_now = now;
    if (!m_running || m_poll.waiting(now))
    {
        return;
    }
    m_poll.wait(now);
    if (m_role == core::Role::Client)
    {
        client_buildings(now);
        client_hidden(now);
        client_maps(now);
        apply_level_states(now);
        return;
    }
    host_buildings(ctx, now);
    host_maps(ctx, now);
    if (!m_track.waiting(now))
    {
        m_track.wait(now);
        track_levels(now);
    }
    if (m_send_levels.due(now))
    {
        host_levels(ctx, now);
    }
}

void BuildingShare::host_buildings(SyncContext& ctx, double now)
{
    for (UObject* building : m_buildings.all(now))
    {
        const core::NetId id = m_entities->add(building);
        const auto level = Buildings::level(building);
        if (id == core::k_no_entity || !level)
        {
            continue;
        }
        if (m_levels.observe(id, *level) == core::BuildingLevels::Seen::Changed)
        {
            ctx.out.broadcast(core::BuildingLevelMsg{id, *level, true});
            m_tracker.open_window(now);
            m_camera_maps = false;
            m_track.reset();
            log_info(k_system, std::format("{} is now level {}; sent to everyone", object_name(building), *level));
        }
    }
}

void BuildingShare::host_maps(SyncContext& ctx, double now)
{
    UObject* gs = m_buildings.game_state(now);
    if (!gs)
    {
        return;
    }
    for (const auto& map : m_unlocked.added(MapUnlocks::bought(gs)))
    {
        ctx.out.broadcast(core::MapUnlockedMsg{map, true});
        m_tracker.open_window(now);
        m_track.reset();
        log_info(k_system, std::format("map {} was bought; sent to everyone", map));
    }
    // Purchases that hide other sublevels, and decorations hidden or shown again, change these.
    auto unload = name_array(gs, k_maps_to_unload);
    auto hidden = core::normalize_hidden(Decorations::hidden(gs));
    if ((m_last_unload && *m_last_unload != unload) || (m_last_hidden && *m_last_hidden != hidden))
    {
        m_tracker.open_window(now);
        m_track.reset();
    }
    m_last_unload = std::move(unload);
    host_hidden(ctx, std::move(hidden));
}

void BuildingShare::track_levels(double now)
{
    std::vector<std::string> names;
    const auto append = [&names](std::vector<std::string> more) {
        names.insert(names.end(), std::make_move_iterator(more.begin()), std::make_move_iterator(more.end()));
    };
    if (UObject* gs = m_buildings.game_state(now))
    {
        append(MapUnlocks::unlocked(gs));
        append(name_array(gs, k_maps_to_unload));
    }
    for (UObject* building : m_buildings.all(now))
    {
        append(name_array(building, k_maps_to_load));
        append(name_array(building, k_maps_to_unload));
    }
    if (!m_camera_maps)
    {
        m_camera_maps = true;
        append(MapUnlocks::upgrade_camera_maps());
    }
    const std::size_t before = m_tracker.tracked().size();
    m_tracker.track(names);
    if (m_tracker.tracked().size() != before)
    {
        log_verbose(k_system, std::format("following {} purchase sublevels", m_tracker.tracked().size()));
    }
}

void BuildingShare::host_levels(SyncContext& ctx, double now)
{
    for (const auto& name : m_tracker.tracked())
    {
        const auto state = m_streams.state(name, now);
        if (!state)
        {
            continue;
        }
        if (const auto msg = m_tracker.observe(name, *state, now))
        {
            ctx.out.broadcast(*msg);
            log_verbose(k_system, std::format("sublevel {}: loaded {}, shown {}; sent to everyone", name, msg->loaded,
                                              msg->visible));
        }
    }
}

void BuildingShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    const double now = ctx.now;
    if (!m_running || m_role != core::Role::Host)
    {
        return;
    }
    host_buildings(ctx, now);
    host_maps(ctx, now);
    track_levels(now);
    for (const auto& msg : m_levels.snapshot())
    {
        ctx.out.to_player(id, msg);
    }
    const auto& hidden = m_last_hidden ? *m_last_hidden : std::vector<std::string>{};
    ctx.out.to_player(id, core::DecorationsHiddenMsg{hidden});
    std::size_t maps = 0;
    for (const auto& map : m_unlocked.all())
    {
        if (!std::binary_search(hidden.begin(), hidden.end(), map))
        {
            ctx.out.to_player(id, core::MapUnlockedMsg{map, false});
            ++maps;
        }
    }
    std::size_t levels = 0;
    for (const auto& name : m_tracker.tracked())
    {
        if (const auto state = m_streams.state(name, now))
        {
            ctx.out.to_player(id, core::LevelStateMsg{name, state->loaded, state->visible});
            ++levels;
        }
    }
    log_info(
        k_system,
        std::format("sent player {} {} building levels, {} bought maps, {} hidden decorations and {} sublevel states",
                    id, m_levels.snapshot().size(), maps, hidden.size(), levels));
}

core::ActionReply BuildingShare::on_upgrade(core::PlayerId from, std::span<const std::uint8_t> args)
{
    const auto path = core::decode_name_arg(args);
    if (!path)
    {
        return {core::ActionStatus::BadArgs, {}, std::nullopt};
    }
    UObject* technology = m_running && m_role == core::Role::Host ? technology_at(*path) : nullptr;
    core::Refusal refusal = core::Refusal::Other;
    const std::string why =
        technology ? m_buildings.upgrade(technology, m_now, refusal) : "it isn't a tech tree node here";
    if (!why.empty())
    {
        log_warn(k_system,
                 std::format("player {} asked to buy tech tree node {}, but {}", from, short_asset(*path), why));
        return {core::ActionStatus::Denied, core::encode_refusal(refusal), std::nullopt};
    }
    UObject* building = m_buildings.building_of(technology, m_now);
    log_info(k_system, std::format("player {} bought tech tree node {} through the host: {} is now level {}", from,
                                   short_asset(*path), object_name(building), Buildings::level(building).value_or(-1)));
    m_tracker.open_window(m_now);
    return {core::ActionStatus::Accepted, {}, core::encode_name_arg(*path)};
}

core::ActionReply BuildingShare::on_building_bought(core::PlayerId from, core::NetId building,
                                                    std::span<const std::uint8_t> args)
{
    const auto level = core::decode_level_arg(args);
    if (!level || building == core::k_no_entity)
    {
        return {core::ActionStatus::BadArgs, {}, std::nullopt};
    }
    UObject* actor = m_running && m_role == core::Role::Host ? m_entities->actor(building) : nullptr;
    const auto current = Buildings::level(actor);
    if (!current || *level <= *current)
    {
        log_warn(k_system, std::format("player {} raised {} to level {} in its own game, but it is level {} here; "
                                       "that purchase may have been paid twice",
                                       from, object_name(actor), *level, current.value_or(-1)));
        const auto refusal = current ? core::Refusal::Owned : core::Refusal::Other;
        return {core::ActionStatus::Denied, core::encode_refusal(refusal), std::nullopt};
    }
    const bool ok = Buildings::set_level(actor, *level, *level != *current + 1);
    log_info(k_system, std::format("player {} bought level {} of {} in its own game; {}", from, *level,
                                   object_name(actor), ok ? "raised it here too" : "SetActorLevel failed here"));
    m_tracker.open_window(m_now);
    return ok ? core::ActionReply{core::ActionStatus::Accepted, {}, core::encode_level_arg(*level)}
              : core::ActionReply{core::ActionStatus::Denied, {}, std::nullopt};
}

core::ActionReply BuildingShare::on_map_bought(core::PlayerId from, std::span<const std::uint8_t> args)
{
    const auto map = core::decode_name_arg(args);
    if (!map)
    {
        return {core::ActionStatus::BadArgs, {}, std::nullopt};
    }
    UObject* gs = m_running && m_role == core::Role::Host ? m_buildings.game_state(m_now) : nullptr;
    std::string why;
    core::Refusal refusal = core::Refusal::Other;
    if (gs && (contains(MapUnlocks::unlocked(gs), *map) || contains(Decorations::hidden(gs), *map)))
    {
        why = "it is already bought here, so it may have been paid twice";
        refusal = core::Refusal::Owned;
    }
    else
    {
        why = unlock_map(*map);
    }
    if (!why.empty())
    {
        log_warn(k_system, std::format("player {} bought map {} in its own game, but {}", from, *map, why));
        return {core::ActionStatus::Denied, core::encode_refusal(refusal), std::nullopt};
    }
    log_info(k_system,
             std::format("player {} bought map {} in its own game; bought here too ({})", from, *map,
                         MapUnlocks::camera_for(*map) ? "loaded by its decoration camera" : "sublevel shown"));
    // Its own screen counted the stat, which reached this game as StatAdded.
    const auto kind = m_purchases.row_kind(*map, m_now);
    announce_map_bought(*map, kind ? &*kind : nullptr);
    return {core::ActionStatus::Accepted, {}, core::encode_name_arg(*map)};
}

} // namespace gsscoop::game
