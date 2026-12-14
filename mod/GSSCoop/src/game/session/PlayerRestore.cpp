// PlayerRecords on a client: what the host kept of this player, given back once the world is up.
#include "core/protocol/Protocol.h"
#include "game/customers/TrunkContents.h"
#include "game/engine/Log.h"
#include "game/items/ItemShare.h"
#include "PlayerRecords.h"

#include <algorithm>
#include <format>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "session";

} // namespace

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
    m_cards_given = 0;
    m_picked.clear();
    m_problems.clear();
    log_info(k_system, std::format("the host kept this player's {}{} tool(s), {} kind(s) of trunk card and {} item(s) "
                                   "it held; giving them back",
                                   msg.has_pose ? "spot, " : "", msg.tools.size(), msg.cards.size(), msg.items.size()));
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
    if (give_tools(now) && give_cards(now) && give_items(now))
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

bool PlayerRecords::give_cards(double now)
{
    if (m_restore->cards.empty())
    {
        return true;
    }
    UObject* character = m_grants.local().character(now);
    UObject* collection = character ? field_object(character, STR("CollectiblesItemsInventory")) : nullptr;
    if (!collection)
    {
        return false;
    }
    // Only the kinds it lacks: the save it loaded may hold some of them already.
    const auto owned = card_counts(collection);
    for (const auto& card : std::exchange(m_restore->cards, {}))
    {
        const bool has = std::any_of(owned.begin(), owned.end(),
                                     [&](const core::TrunkItem& c) { return c.item_class == card.item_class; });
        if (!has)
        {
            m_cards_given += game::give_cards(collection, {card}, m_card_classes);
        }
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
    if (m_cards_given > 0)
    {
        text += std::format(", {} kind(s) of trunk card given back", m_cards_given);
    }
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
