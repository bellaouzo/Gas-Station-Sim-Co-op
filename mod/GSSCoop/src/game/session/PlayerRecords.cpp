#include "PlayerRecords.h"

#include "core/protocol/Protocol.h"
#include "game/customers/TrunkShare.h"
#include "game/engine/Log.h"
#include "game/items/CollectibleShare.h"
#include "game/items/ItemShare.h"
#include "game/items/ToolCarry.h"
#include "game/PlayerActions.h"
#include "game/players/PuppetManager.h"

#include <algorithm>
#include <cmath>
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

void PlayerRecords::install(HookRegistry&)
{
    m_actions.handle(core::k_action_can_fuel,
                     [this](core::PlayerId from, core::NetId, auto args) { return on_can_fuel(from, args); });
}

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
    m_trunks.take_card_grants();
    m_report_after = ctx.now + k_first_fuel_report;
    m_reported_fuel.reset();
    m_fuel_unreadable = false;
    m_singletons.clear();
    if (ctx.role == core::Role::Client)
    {
        // A file of the client's own that shares the host's save name is some other world's.
        m_joined_world = true;
        m_book.clear();
        return;
    }
    if (!m_book.empty())
    {
        std::string names;
        for (const auto& [key, r] : m_book.records())
        {
            names += (names.empty() ? "" : ", ") + r.name;
        }
        log_info(k_system, std::format("this world has records of {} player(s) ({}); they get them back when they "
                                       "join",
                                       m_book.records().size(), names));
    }
}

void PlayerRecords::stop()
{
    if (m_running && m_role == core::Role::Host)
    {
        take_cards();
    }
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
    if (m_keys.empty())
    {
        return;
    }
    const auto players = ctx.session.players();
    for (const auto& [id, key] : m_keys)
    {
        const auto it = std::ranges::find(players, id, &core::PlayerView::id);
        note(m_book.at(key, it == players.end() ? std::string() : it->name), id);
    }
}

void PlayerRecords::take_cards()
{
    auto grants = m_trunks.take_card_grants();
    for (auto& grant : m_collectibles.take_card_grants())
    {
        grants.push_back(std::move(grant));
    }
    for (const auto& [id, cards] : grants)
    {
        const auto key = m_keys.find(id);
        core::PlayerRecord* record = key == m_keys.end() ? nullptr : m_book.find(key->second);
        if (record)
        {
            record->add_cards(cards);
        }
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
        report_can_fuel(ctx);
        return;
    }
    if (m_refresh.due(ctx.now))
    {
        refresh(ctx);
        take_cards();
    }
}

core::ActionReply PlayerRecords::on_can_fuel(core::PlayerId from, std::span<const std::uint8_t> args)
{
    const auto fuel = core::decode_can_fuel(args);
    if (!fuel)
    {
        return {core::ActionStatus::BadArgs, {}, std::nullopt};
    }
    const auto key = m_keys.find(from);
    core::PlayerRecord* record = !m_running || key == m_keys.end() ? nullptr : m_book.find(key->second);
    if (!record)
    {
        return {core::ActionStatus::Denied, {}, std::nullopt};
    }
    if (!record->can_fuel || std::abs(*record->can_fuel - *fuel) > 0.01f)
    {
        log_info(k_system, std::format("player {} ({})'s jerry can holds {:.1f} fuel", from, record->name, *fuel));
    }
    record->can_fuel = *fuel;
    return {};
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
    take_cards();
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
             std::format("kept player {} ({})'s {}, {} tool(s), {} kind(s) of trunk card{} for when it comes back", id,
                         record->name, record->pose ? "spot" : "name", record->tools.size(), record->cards.size(),
                         held_text(record->items.size())));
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

} // namespace gsscoop::game
