// BuildingShare's owned decorations shown or hidden (AGSSGameState.DecorationsHidden).
#include "BuildingShare.h"
#include "core/protocol/ActionMessages.h"
#include "core/protocol/BuildingMessages.h"
#include "game/engine/Log.h"
#include "game/PlayerActions.h"

#include <algorithm>
#include <format>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "building";

bool contains(const std::vector<std::string>& names, const std::string& name)
{
    return std::find(names.begin(), names.end(), name) != names.end();
}

const char* verb(bool hidden)
{
    return hidden ? "hid" : "showed";
}

const char* state(bool hidden)
{
    return hidden ? "hidden" : "shown";
}

} // namespace

void BuildingShare::install_decorations()
{
    m_actions.handle(core::k_action_decoration_shown,
                     [this](core::PlayerId from, core::NetId, auto args) { return on_toggle(from, args); });
    m_actions.listen(core::k_action_decoration_shown, [](const core::ActionAppliedMsg& a) {
        if (const auto t = core::decode_toggle_arg(a.data))
        {
            log_info(k_system, std::format("player {} {} decoration {}", a.by, verb(t->hidden), t->map));
        }
    });
}

void BuildingShare::host_hidden(SyncContext& ctx, std::vector<std::string> hidden)
{
    // Hidden decorations are still owned, so showing one again is no purchase.
    if (m_unlocked.seeded())
    {
        for (const auto& map : hidden)
        {
            m_unlocked.insert(map);
        }
    }
    if (m_last_hidden && *m_last_hidden == hidden)
    {
        return;
    }
    ctx.out.broadcast(core::DecorationsHiddenMsg{hidden});
    if (m_last_hidden)
    {
        for (const auto& t : core::hidden_changes(hidden, *m_last_hidden))
        {
            log_info(k_system, std::format("decoration {} was {} here; sent to everyone", t.map, state(t.hidden)));
        }
    }
    m_last_hidden = std::move(hidden);
}

core::ActionReply BuildingShare::on_toggle(core::PlayerId from, std::span<const std::uint8_t> args)
{
    const auto t = core::decode_toggle_arg(args);
    if (!t)
    {
        return {core::ActionStatus::BadArgs, {}, std::nullopt};
    }
    UObject* gs = m_running && m_role == core::Role::Host ? m_buildings.game_state(m_now) : nullptr;
    if (!gs)
    {
        return {core::ActionStatus::Denied, {}, std::nullopt};
    }
    const bool hidden = contains(Decorations::hidden(gs), t->map);
    const bool shown = !hidden && contains(MapUnlocks::unlocked(gs), t->map);
    if (t->hidden ? hidden : shown)
    {
        log_info(k_system,
                 std::format("player {} {} decoration {}; it already is here", from, verb(t->hidden), t->map));
        return {core::ActionStatus::Accepted, {}, std::nullopt};
    }
    std::string why;
    if (!hidden && !shown)
    {
        why = "it isn't bought here";
    }
    else if (!apply_toggle(*t))
    {
        why = "no decoration camera here has it";
    }
    if (!why.empty())
    {
        log_warn(k_system,
                 std::format("player {} {} decoration {} in its own game, but {}", from, verb(t->hidden), t->map, why));
        return {core::ActionStatus::Denied, {}, std::nullopt};
    }
    Decorations::refresh_screens();
    m_tracker.open_window(m_now);
    log_info(k_system,
             std::format("player {} {} decoration {}; {} here too", from, verb(t->hidden), t->map, state(t->hidden)));
    return {core::ActionStatus::Accepted, {}, core::encode_toggle_arg(*t)};
}

bool BuildingShare::apply_toggle(const core::DecorationToggle& toggle)
{
    UObject* camera = MapUnlocks::camera_for(toggle.map);
    if (!camera)
    {
        return false;
    }
    return toggle.hidden ? m_decorations.hide(camera, toggle.map) : m_decorations.show(camera, toggle.map);
}

void BuildingShare::on_hidden(const core::DecorationsHiddenMsg& msg, double now)
{
    if (!m_running || m_role != core::Role::Client)
    {
        return;
    }
    for (const auto& map : msg.maps)
    {
        m_map_follower.on_host(map);
    }
    m_hidden.on_host(msg.maps);
    client_hidden(now);
}

void BuildingShare::client_hidden(double now)
{
    UObject* gs = m_buildings.game_state(now);
    if (!gs)
    {
        return;
    }
    const auto local = Decorations::hidden(gs);
    // A decoration shown again comes back into UnlockedMaps; it was owned all along, not bought here.
    for (const auto& map : local)
    {
        m_map_follower.on_host(map);
    }
    for (auto& t : m_hidden.local(local))
    {
        log_info(k_system, std::format("this player {} decoration {}; asking the host", verb(t.hidden), t.map));
        m_toggle_requests.push_back(std::move(t));
    }
    const auto due = m_hidden.take_due(local);
    if (due.empty())
    {
        return;
    }
    std::size_t applied = 0;
    for (const auto& t : due)
    {
        if (apply_toggle(t))
        {
            ++applied;
            log_info(k_system, std::format("decoration {} {} like the host's", t.map, state(t.hidden)));
        }
        else if (m_logged.insert("decoration " + t.map).second)
        {
            log_warn(k_system, std::format("decoration {} is {} on the host, but no decoration camera here has it",
                                           t.map, state(t.hidden)));
        }
    }
    m_hidden.rebase(Decorations::hidden(gs));
    if (applied)
    {
        Decorations::refresh_screens();
    }
}

void BuildingShare::send_toggles(SyncContext& ctx)
{
    for (auto& t : std::exchange(m_toggle_requests, {}))
    {
        const core::Bytes args = core::encode_toggle_arg(t);
        m_actions.request(ctx, core::k_action_decoration_shown, core::k_no_entity, args,
                          [this, t = std::move(t)](const core::ActionOutcome& outcome) {
                              const bool ok = outcome.status == core::ActionStatus::Accepted;
                              if (!m_running)
                              {
                                  return;
                              }
                              m_hidden.answered(t, ok);
                              if (ok)
                              {
                                  log_info(k_system,
                                           std::format("the host has decoration {} {} too", t.map, state(t.hidden)));
                                  return;
                              }
                              log_warn(k_system, std::format("the host did not take decoration {} as {} (status {}); "
                                                             "putting it back like the host's",
                                                             t.map, state(t.hidden), static_cast<int>(outcome.status)));
                          });
    }
}

} // namespace gsscoop::game
