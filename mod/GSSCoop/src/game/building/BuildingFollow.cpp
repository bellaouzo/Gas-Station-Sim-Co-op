// BuildingShare's client side.
#include "BuildingShare.h"
#include "core/protocol/ActionMessages.h"
#include "core/protocol/BuildingMessages.h"
#include "core/sync/PurchaseRefusal.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"
#include "game/Notices.h"
#include "game/PlayerActions.h"
#include "game/ui/MenuWidgets.h"

#include <algorithm>
#include <format>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "building";
constexpr double k_upgrade_maps_window = 5.0;
constexpr float k_message_seconds = 4.f;

const Prop<UObject*> k_current_tab{L"CurrentTab"}; // UMainPC

const char* shown_text(core::StreamState s)
{
    return !s.loaded ? "unloaded" : s.visible ? "loaded and shown" : "loaded and hidden";
}

} // namespace

void BuildingShare::routes(SyncRouter& router)
{
    router.on<core::BuildingLevelMsg>(
        [this](SyncContext& ctx, core::PlayerId, const core::BuildingLevelMsg& m) { on_level(m, ctx.now); });
    router.on<core::MapUnlockedMsg>(
        [this](SyncContext& ctx, core::PlayerId, const core::MapUnlockedMsg& m) { on_map(m, ctx.now); });
    router.on<core::LevelStateMsg>(
        [this](SyncContext& ctx, core::PlayerId, const core::LevelStateMsg& m) { on_level_state(m, ctx.now); });
    router.on<core::DecorationsHiddenMsg>(
        [this](SyncContext& ctx, core::PlayerId, const core::DecorationsHiddenMsg& m) { on_hidden(m, ctx.now); });
}

core::ActionDone BuildingShare::purchase_done(Request request)
{
    return [this, what = std::move(request.what), action = request.action, map = std::move(request.map),
            achievement = std::move(request.achievement)](const core::ActionOutcome& outcome) {
        if (!map.empty())
        {
            m_pending.done(map);
        }
        if (outcome.status != core::ActionStatus::Accepted)
        {
            tell_refusal(what, outcome,
                         action == core::k_action_building_bought || action == core::k_action_map_bought);
            return;
        }
        log_info(k_system, std::format("the host applied {}", what));
        if (action == core::k_action_upgrade && Buildings::close_pc_screen())
        {
            log_info(k_system, "closed the PC screen so the upgrade shows");
        }
        if (m_running)
        {
            grant_purchase(action, what, map, achievement);
        }
    };
}

// The game's own alert on the open PC screen, where the purchase was made; a toast if the PC was closed.
void BuildingShare::tell_refusal(const std::string& what, const core::ActionOutcome& outcome, bool reported)
{
    const core::Refusal why = core::decode_refusal(outcome.data);
    const std::string text = core::refusal_text(outcome.status, why, reported);
    UObject* pc = m_running ? Buildings::open_pc_screen() : nullptr;
    UObject* tab = k_current_tab.object(pc);
    const bool shown = show_game_message(tab ? tab : pc, widen(text), k_message_seconds);
    if (!shown && m_running)
    {
        m_notices.add(text, core::ToastKind::Warning);
    }
    log_info(k_system, std::format("the host did not apply {} (status {}, reason {}); told the player \"{}\" {}", what,
                                   static_cast<int>(outcome.status), static_cast<int>(why), text,
                                   shown ? "on the PC screen" : "in a toast"));
}

void BuildingShare::send_requests(SyncContext& ctx)
{
    for (auto& r : std::exchange(m_requests, {}))
    {
        const core::ActionId action = r.action;
        const core::NetId entity = r.entity;
        core::Bytes args = std::move(r.args);
        m_actions.request(ctx, action, entity, std::move(args), purchase_done(std::move(r)));
    }
}

void BuildingShare::on_level(const core::BuildingLevelMsg& msg, double now)
{
    if (!m_running || m_role != core::Role::Client)
    {
        return;
    }
    m_building_ids.insert(msg.building);
    m_follower.on_host(msg);
    client_buildings(now);
}

void BuildingShare::client_buildings(double)
{
    for (const auto& msg : m_follower.take_ready([this](core::NetId id) { return m_entities->actor(id) != nullptr; }))
    {
        apply_level(msg);
    }
    for (const core::NetId id : m_building_ids)
    {
        UObject* actor = m_entities->actor(id);
        const auto level = Buildings::level(actor);
        const auto bought = level ? m_follower.local(id, *level) : std::nullopt;
        if (!bought)
        {
            continue;
        }
        const std::string what = std::format("level {} of {}", *bought, object_name(actor));
        m_requests.push_back(Request{core::k_action_building_bought, id, core::encode_level_arg(*bought), what});
        log_info(k_system, std::format("this game raised {} to level {} by itself; sending it to the host",
                                       object_name(actor), *bought));
    }
}

void BuildingShare::apply_level(const core::BuildingLevelMsg& msg)
{
    UObject* actor = m_entities->actor(msg.building);
    const auto local = Buildings::level(actor);
    if (!local)
    {
        return;
    }
    const core::LevelStep step = core::level_step(*local, msg);
    if (step == core::LevelStep::None)
    {
        return;
    }
    if (step == core::LevelStep::Ahead)
    {
        if (m_logged.insert("ahead " + object_name(actor)).second)
        {
            log_warn(k_system, std::format("{} is level {} here but {} on the host; left as it is", object_name(actor),
                                           *local, msg.level));
        }
        return;
    }
    const bool upgrade = step == core::LevelStep::Upgrade;
    if (!Buildings::set_level(actor, msg.level, !upgrade))
    {
        log_error(k_system,
                  std::format("could not set {} to level {}: SetActorLevel is missing", object_name(actor), msg.level));
        return;
    }
    if (upgrade)
    {
        m_upgraded_at = m_now;
    }
    log_info(k_system, std::format("{} is now level {} like the host's ({})", object_name(actor), msg.level,
                                   upgrade ? "upgraded" : "loaded like a save"));
}

void BuildingShare::on_map(const core::MapUnlockedMsg& msg, double now)
{
    if (!m_running || m_role != core::Role::Client)
    {
        return;
    }
    m_map_follower.on_host(msg.map);
    if (!apply_map(msg.map, msg.live, now))
    {
        m_waiting_maps.push_back(msg.map);
    }
}

bool BuildingShare::apply_map(const std::string& map, bool live, double now)
{
    UObject* gs = m_buildings.game_state(now);
    if (!gs)
    {
        return false;
    }
    const auto have = MapUnlocks::unlocked(gs);
    if (std::find(have.begin(), have.end(), map) != have.end())
    {
        return true;
    }
    if (!MapUnlocks::add(gs, map))
    {
        log_error(k_system, std::format("could not add map {} to this game's UnlockedMaps", map));
        return true;
    }
    UObject* camera = MapUnlocks::camera_for(map);
    if (camera)
    {
        m_maps.load(camera, map);
    }
    MapUnlocks::notify(map);
    if (live)
    {
        MapPurchases::refresh_screens();
    }
    log_info(k_system, std::format("map {} {} like the host's ({})", map, live ? "bought" : "added",
                                   camera ? "loaded by its decoration camera" : "its sublevel follows the host's"));
    return true;
}

void BuildingShare::client_maps(double now)
{
    UObject* gs = m_buildings.game_state(now);
    if (!gs)
    {
        return;
    }
    for (auto& map : std::exchange(m_waiting_maps, {}))
    {
        if (!apply_map(map, true, now))
        {
            m_waiting_maps.push_back(std::move(map));
        }
    }
    for (const auto& map : m_map_follower.local(MapUnlocks::bought(gs)))
    {
        // An upgrade unlocks the building's addon maps by itself, as the host's own upgrade did.
        if (m_upgraded_at && now - *m_upgraded_at < k_upgrade_maps_window)
        {
            m_map_follower.on_host(map);
            log_info(k_system, std::format("map {} came with the host's building upgrade; not reported", map));
            continue;
        }
        m_requests.push_back(
            Request{core::k_action_map_bought, core::k_no_entity, core::encode_name_arg(map), "map " + map});
        log_info(k_system, std::format("this game bought map {} by itself; sending it to the host", map));
    }
}

void BuildingShare::on_level_state(const core::LevelStateMsg& msg, double now)
{
    if (!m_running || m_role != core::Role::Client)
    {
        return;
    }
    m_waiting_states[msg.level] = core::StreamState{msg.loaded, msg.visible};
    apply_level_states(now);
}

std::optional<std::vector<core::LevelShown>> BuildingShare::level_set(double now)
{
    if (!m_running || Buildings::open_pc_screen())
    {
        return std::nullopt;
    }
    const auto readings = m_streams.readings(now);
    if (readings.empty())
    {
        return std::nullopt;
    }
    return core::level_set(readings);
}

void BuildingShare::follow_levels(const std::vector<core::LevelStateMsg>& states, double now)
{
    if (!m_running || m_role != core::Role::Client)
    {
        return;
    }
    for (const auto& s : states)
    {
        m_waiting_states[s.level] = core::StreamState{s.loaded, s.visible};
    }
    apply_level_states(now);
}

void BuildingShare::apply_level_states(double now)
{
    for (auto it = m_waiting_states.begin(); it != m_waiting_states.end();)
    {
        const auto& [name, want] = *it;
        const auto have = m_streams.state(name, now);
        if (!have)
        {
            if (m_logged.insert("missing " + name).second)
            {
                log_warn(k_system, std::format("the host's sublevel {} isn't in this world; waiting for it", name));
            }
            ++it;
            continue;
        }
        if (*have != want)
        {
            const bool ok = m_streams.apply(name, want, now);
            log_info(k_system, std::format("sublevel {} {} like the host's{}", name, shown_text(want),
                                           ok ? "" : " (SetShouldBeLoaded or SetShouldBeVisible failed)"));
        }
        it = m_waiting_states.erase(it);
    }
}

void BuildingShare::on_applied(const core::ActionAppliedMsg& applied)
{
    if (!m_running)
    {
        return;
    }
    const auto name = core::decode_name_arg(applied.data);
    const auto level = core::decode_level_arg(applied.data);
    if (applied.action == core::k_action_upgrade && name)
    {
        log_info(k_system, std::format("player {} bought tech tree node {} through the host", applied.by, *name));
    }
    else if (applied.action == core::k_action_map_bought && name)
    {
        log_info(k_system, std::format("player {} bought map {}", applied.by, *name));
    }
    else if ((applied.action == core::k_action_buy_decoration || applied.action == core::k_action_buy_camper) && name)
    {
        log_info(k_system, std::format("player {} bought {} {} through the host", applied.by,
                                       applied.action == core::k_action_buy_camper ? "camper" : "decoration", *name));
    }
    else if (applied.action == core::k_action_building_bought && level)
    {
        log_info(k_system, std::format("player {} bought level {} of building {}", applied.by, *level, applied.entity));
    }
}

} // namespace gsscoop::game
