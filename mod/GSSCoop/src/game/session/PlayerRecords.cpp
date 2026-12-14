#include "PlayerRecords.h"

#include "core/protocol/Protocol.h"
#include "game/engine/Log.h"
#include "game/items/ItemShare.h"
#include "game/items/ToolCarry.h"
#include "game/players/PuppetManager.h"

#include <format>
#include <utility>

namespace gsscoop::game
{
namespace
{

constexpr const char* k_system = "session";

std::string held_text(std::size_t items)
{
    return items == 0 ? std::string() : std::format(" and {} item(s) in its hands", items);
}

} // namespace

void PlayerRecords::routes(SyncRouter& router)
{
    router.on<core::PlayerRestoreMsg>(
        [this](SyncContext& ctx, core::PlayerId, const core::PlayerRestoreMsg& m) { on_restore(m, ctx.now); });
}

void PlayerRecords::start(SyncContext& ctx)
{
    SyncSystem::start(ctx);
    m_keys.clear();
    m_held.clear();
    m_restore.reset();
}

void PlayerRecords::stop()
{
    SyncSystem::stop();
    m_book.end_session();
    m_keys.clear();
    m_held.clear();
    m_restore.reset();
}

std::string PlayerRecords::name_of(const core::Session& session, core::PlayerId id) const
{
    for (const auto& p : session.players())
    {
        if (p.id == id)
        {
            return p.name;
        }
    }
    return {};
}

void PlayerRecords::note(core::PlayerRecord& record, core::PlayerId id) const
{
    if (const auto pose = m_puppets.newest(id))
    {
        record.pose = core::Pose{pose->pos, pose->rot, {}};
    }
    const core::ToolCarryMsg* tool = m_tools.holding(id);
    record.hold_tool(tool ? tool->tool_class : std::string());
}

void PlayerRecords::refresh(SyncContext& ctx)
{
    for (const auto& [id, key] : m_keys)
    {
        note(m_book.at(key, name_of(ctx.session, id)), id);
    }
}

void PlayerRecords::tick(SyncContext& ctx)
{
    if (!m_running)
    {
        return;
    }
    if (ctx.role == core::Role::Client)
    {
        apply(ctx.now);
        return;
    }
    if (m_refresh.due(ctx.now))
    {
        refresh(ctx);
    }
}

void PlayerRecords::on_join(SyncContext& ctx, core::PlayerId id)
{
    const std::uint64_t key = ctx.session.player_key(id);
    if (!m_running || key == 0)
    {
        return;
    }
    for (const auto& [other, other_key] : m_keys)
    {
        if (other_key == key && other != id)
        {
            log_warn(k_system,
                     std::format("player {} has the same player key as player {}; nothing is kept for it", id, other));
            return;
        }
    }
    m_keys[id] = key;
    const auto held = m_held.find(id);
    const bool rejoined = held != m_held.end() && held->second == key;
    if (held != m_held.end())
    {
        m_held.erase(held);
    }
    const std::string name = name_of(ctx.session, id);
    core::PlayerRecord* record = m_book.find(key);
    if (!record)
    {
        m_book.at(key, name);
        return;
    }
    std::vector<core::NetId> items;
    std::vector<std::string> classes;
    for (const core::NetId item : std::exchange(record->items, {}))
    {
        if (auto cls = m_items.left_with_host(item))
        {
            items.push_back(item);
            classes.push_back(std::move(*cls));
        }
    }
    const core::PlayerRestoreMsg msg = core::restore_msg(*record, rejoined, std::move(items));
    record->name = name;
    if (core::restores_nothing(msg))
    {
        return;
    }
    ctx.out.to_player(id, msg);
    log_info(k_system, core::describe_restore(id, name, msg, classes));
}

void PlayerRecords::on_left(SyncContext& ctx, core::PlayerId id)
{
    const auto it = m_keys.find(id);
    if (!m_running || it == m_keys.end())
    {
        return;
    }
    const std::uint64_t key = it->second;
    m_keys.erase(it);
    core::PlayerRecord* record = m_book.find(key);
    if (!record)
    {
        return;
    }
    note(*record, id);
    // Before ItemShare hands them over to the host.
    record->items = m_items.held_by(id);
    const bool held = ctx.session.held_slots().reserved(id);
    if (held)
    {
        m_held[id] = key;
    }
    else
    {
        record->items.clear();
    }
    log_info(k_system,
             std::format("kept player {} ({})'s {}, {} tool(s){} for when it comes back", id, record->name,
                         record->pose ? "spot" : "name", record->tools.size(), held_text(record->items.size())));
}

void PlayerRecords::on_slot_released(const core::ev::SlotReleased& e)
{
    std::size_t items = 0;
    if (const auto it = m_held.find(e.id); it != m_held.end())
    {
        if (core::PlayerRecord* record = m_book.find(it->second))
        {
            items = std::exchange(record->items, {}).size();
        }
        m_held.erase(it);
    }
    const std::string kept =
        items == 0 ? std::string() : std::format("; the {} item(s) it held stay where they fell", items);
    switch (e.why)
    {
    case core::ev::SlotEnd::Expired:
        log_info(k_system, std::format("player {} ({}) did not come back within {:.0f} min; its held slot is free{}",
                                       e.id, e.name, core::k_rejoin_grace / 60, kept));
        break;
    case core::ev::SlotEnd::GivenUp:
        log_info(k_system, std::format("the session is full; gave the slot held for player {} ({}) to a new player{}",
                                       e.id, e.name, kept));
        break;
    case core::ev::SlotEnd::Kicked:
        log_info(k_system, std::format("cleared the slot held for player {} ({}){}", e.id, e.name, kept));
        break;
    }
}

std::string PlayerRecords::dump() const
{
    if (m_book.empty())
    {
        return {};
    }
    std::string line = std::format("player records: {}", m_book.records().size());
    for (const auto& [key, r] : m_book.records())
    {
        line += std::format("; '{}' {} tool(s){}{}", r.name, r.tools.size(), r.pose ? ", spot" : "",
                            held_text(r.items.size()));
    }
    return line;
}

void PlayerRecords::on_restore(const core::PlayerRestoreMsg& msg, double now)
{
    if (!m_running)
    {
        return;
    }
    m_restore = msg;
    m_restore_until = now + k_apply_timeout;
    m_moved = !msg.has_pose;
    m_next_tool = 0;
    m_tools_given = 0;
    m_picked.clear();
    m_problems.clear();
    log_info(k_system, std::format("the host kept this player's {}{} tool(s) and {} item(s) it held; giving them back",
                                   msg.has_pose ? "spot, " : "", msg.tools.size(), msg.items.size()));
}

void PlayerRecords::apply(double now)
{
    if (!m_restore)
    {
        return;
    }
    if (now > m_restore_until)
    {
        m_problems.push_back("ran out of time");
        finish();
        return;
    }
    LocalPlayer& local = m_grants.local();
    if (!local.pawn(now) || local.game_loading(now) == true)
    {
        return;
    }
    if (!m_moved)
    {
        m_moved = local.teleport(core::Pose{m_restore->pos, m_restore->rot, {}}, now);
        if (!m_moved)
        {
            return;
        }
    }
    if (give_tools(now) && give_items(now))
    {
        finish();
    }
}

bool PlayerRecords::give_tools(double now)
{
    while (m_next_tool < m_restore->tools.size())
    {
        const std::string& tool = m_restore->tools[m_next_tool];
        switch (m_grants.give(tool, now))
        {
        case KeyGrant::Wait:
            return false;
        case KeyGrant::Given:
            ++m_tools_given;
            break;
        case KeyGrant::Failed:
            m_problems.push_back("could not give " + core::short_class(tool));
            break;
        case KeyGrant::Had:
            break;
        }
        ++m_next_tool;
    }
    return true;
}

bool PlayerRecords::give_items(double now)
{
    auto& items = m_restore->items;
    while (!items.empty())
    {
        const auto picked = m_items.pick_up(items.front(), m_grants.local().pawn(now));
        if (!picked)
        {
            return false; // the host's copy list hasn't reached this machine yet
        }
        if (*picked)
        {
            m_picked.push_back(std::format("item {}", items.front()));
        }
        else
        {
            m_problems.push_back(std::format("could not pick item {} up; it lies where it fell", items.front()));
        }
        items.erase(items.begin());
    }
    return true;
}

void PlayerRecords::finish()
{
    const core::PlayerRestoreMsg& r = *m_restore;
    std::string text =
        std::format("back in the host's world{}: {} of {} tool(s) were missing and given back",
                    r.has_pose && m_moved ? " where this player was" : "", m_tools_given, r.tools.size());
    if (!m_picked.empty())
    {
        text += std::format(", picked {} up again", m_picked.front());
    }
    if (!r.held_tool.empty())
    {
        text += std::format("; the {} it held is in its tools (take it out from the tool menu)",
                            core::short_class(r.held_tool));
    }
    for (const auto& problem : m_problems)
    {
        text += "; " + problem;
    }
    if (m_problems.empty())
    {
        log_info(k_system, text);
    }
    else
    {
        log_warn(k_system, text);
    }
    m_restore.reset();
}

} // namespace gsscoop::game
