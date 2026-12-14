// PlayerRecords on a client: what the host kept of this player, given back once the world is up.
#include "core/protocol/Protocol.h"
#include "core/sync/ToolMenu.h"
#include "game/customers/TrunkContents.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"
#include "game/items/ItemShare.h"
#include "game/PlayerActions.h"
#include "PlayerRecords.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "session";

// AJerryCan has no fuel of its own: the can is spawned anew from the tool menu each time and its GetFuel and
// SetFuel go through the game state, which the save keeps (FGameStateSave.JerryCanFuel).
const Prop<float> k_can_fuel{L"JerryCanFuel"};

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
    m_fuel_given = msg.has_can_fuel ? std::nullopt : std::optional<bool>(false);
    m_tool_in_hand = msg.held_tool.empty() ? std::optional<bool>(false) : std::nullopt;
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
    // The held tool last: it needs its key item back, and a product picked up again fills the hands first.
    if (give_tools(now) && give_can_fuel(now) && give_cards(now) && give_items(now) && take_out_held_tool(now))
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

bool PlayerRecords::give_can_fuel(double now)
{
    if (m_fuel_given)
    {
        return true;
    }
    UObject* state = m_singletons.find(L"GSSGameState", now);
    if (!state)
    {
        return false;
    }
    m_fuel_given = k_can_fuel.set(state, m_restore->can_fuel);
    if (!*m_fuel_given)
    {
        m_problems.push_back("could not set the jerry can's fuel");
    }
    return true;
}

bool PlayerRecords::take_out_held_tool(double now)
{
    if (m_tool_in_hand)
    {
        return true;
    }
    LocalPlayer& local = m_grants.local();
    UObject* character = local.character(now);
    if (!character)
    {
        return false;
    }
    const std::string tool = core::short_class(m_restore->held_tool);
    m_tool_in_hand = false;
    const auto slot = core::tool_menu_slot(tool);
    if (!slot)
    {
        m_problems.push_back(std::format("no tool menu slot takes out the {}", tool));
        return true;
    }
    if (character != local.pawn(now) || live_actor(field_object(character, STR("HandleActor"))))
    {
        m_problems.push_back(std::format("its hands were not free, so the {} it held stays in its tools", tool));
        return true;
    }
    FunctionCall call(character, STR("SpawnTool"));
    const bool called = call.set<std::uint8_t>("ToolChoice", *slot) && call.invoke();
    UObject* held = field_object(character, STR("HandleActor"));
    m_tool_in_hand = called && live_actor(held) && core::short_class(class_path(held)) == tool;
    if (!*m_tool_in_hand)
    {
        m_problems.push_back(std::format("could not take the {} it held out of the tool menu (slot {})", tool, *slot));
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
    if (m_fuel_given == true)
    {
        text += std::format(", the jerry can holds {:.1f} fuel again", r.can_fuel);
    }
    if (m_tool_in_hand == true)
    {
        text += std::format("; the {} it held is in its hands again", core::short_class(r.held_tool));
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

void PlayerRecords::report_can_fuel(SyncContext& ctx)
{
    if (m_restore || ctx.now < m_report_after || !m_refresh.due(ctx.now))
    {
        return;
    }
    LocalPlayer& local = m_grants.local();
    if (!local.pawn(ctx.now) || local.game_loading(ctx.now) != false)
    {
        return;
    }
    UObject* state = m_singletons.find(L"GSSGameState", ctx.now);
    if (!state)
    {
        return;
    }
    const auto fuel = k_can_fuel.get(state);
    if (!fuel || !core::plausible_can_fuel(*fuel))
    {
        if (!std::exchange(m_fuel_unreadable, true))
        {
            log_warn(k_system, "can't read this player's jerry can fuel; the host won't keep it");
        }
        return;
    }
    if (m_reported_fuel && std::abs(*m_reported_fuel - *fuel) <= 0.01f)
    {
        return;
    }
    m_reported_fuel = *fuel;
    m_actions.request(ctx, core::k_action_can_fuel, core::k_no_entity, core::encode_can_fuel(*fuel),
                      [this](const core::ActionOutcome& outcome) {
                          if (outcome.status == core::ActionStatus::TimedOut)
                          {
                              m_reported_fuel.reset(); // sent again on the next refresh
                          }
                      });
}

} // namespace gsscoop::game
