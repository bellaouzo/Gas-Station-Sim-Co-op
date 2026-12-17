// The part of BinShare that handles hooks, messages and actions.
#include "BinShare.h"
#include "core/Bytes.h"
#include "core/protocol/Protocol.h"
#include "core/ScopedSet.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/Notices.h"
#include "game/PlayerActions.h"
#include "TrashBins.h"

#include <format>
#include <Unreal/UObject.hpp>
#include <utility>
#include <variant>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "bins";

} // namespace

// A bin counts trash inside the thrower's Item:UseItem (interaction.md, flows G, H, J), or when an item
// thrown from further away lands in it a moment later. Any other overlap is a copy another player threw or
// the litter sync placed, and that player's game already counted it.
bool BinShare::blocks_overlap(UObject* bin, UObject* other)
{
    if (!m_running || m_using.inside(HookRegistry::frame()) || bin_id(bin) == core::k_no_entity)
    {
        return false;
    }
    if (const auto it = m_released.find(other); other && it != m_released.end())
    {
        if (m_now - it->second <= k_landing_window)
        {
            ++m_landing;
            return false;
        }
    }
    if (m_blocked++ == 0)
    {
        log_info(k_system, "a bin overlap outside this player's throw was skipped; only throws fill bins");
    }
    return true;
}

void BinShare::on_fill(HookCall& call)
{
    if (m_running && host())
    {
        m_poll.reset(); // the new level goes out on the next tick
        return;
    }
    if (!m_running || host() || m_applying || (!m_using.inside(HookRegistry::frame()) && m_landing == 0))
    {
        return;
    }
    const core::NetId bin = bin_id(call.self());
    const core::BinFillMsg msg{bin, call.get<float>("TrashCapacity").value_or(0.f),
                               call.get<bool>("IgnoreLimit").value_or(false)};
    if (!msg.valid())
    {
        return;
    }
    m_fills.push_back(msg);
    m_sync.reported(bin, m_now);
    ++m_reported;
    log_info(k_system, std::format("this player put {:.0f} into bin {}; telling the host", msg.amount, bin));
}

// The bag tool's click runs SimpleInteraction from Blueprint, and the Blueprint finds the player itself
// (GetGSSPlayerCharacter), so Pawn may be empty: the local player stands in for it.
bool BinShare::on_empty_click(HookCall& call)
{
    if (!m_running || host() || m_passing)
    {
        return false;
    }
    UObject* bin = call.self();
    const core::NetId id = bin_id(bin);
    UObject* given = call.get<UObject*>("Pawn").value_or(nullptr);
    UObject* pawn = given ? given : m_pawn.Get();
    const float capacity = bin_level(bin).capacity;
    const bool bag = m_bagging.inside(HookRegistry::frame()) || holds_trash_bag(pawn);
    if (id == core::k_no_entity || !bag || capacity <= 0.f)
    {
        if (id != core::k_no_entity)
        {
            log_info(k_system, std::format("bin {} clicked at {:.0f}: trash bag {}, pawn {}; not an emptying", id,
                                           capacity, bag ? "yes" : "no", given ? "given" : "empty"));
        }
        return false; // the game shows its own hint
    }
    if (!m_ask)
    {
        m_ask = Ask{id,
                    FWeakObjectPtr(bin),
                    FWeakObjectPtr(pawn),
                    FWeakObjectPtr(call.get<UObject*>("UPrimitiveComponent").value_or(nullptr)),
                    false,
                    false};
        log_info(k_system, std::format("asking the host to empty bin {}", id));
    }
    return true;
}

// The click wasn't caught, or a vacuum gun shot emptied the bin (its projectile calls EmptyTrash straight
// from Blueprint), so this game emptied its bin and made the bag already. The host is asked to empty its bin
// too, rather than this bin being put back to the host's level.
void BinShare::on_local_empty(UObject* bin)
{
    const float before = std::exchange(m_empty_before, 0.f);
    if (!m_running || host() || m_applying || m_passing || before <= 0.f)
    {
        return;
    }
    const core::NetId id = bin_id(bin);
    const bool vacuum = m_vacuuming.inside(HookRegistry::frame());
    if (id == core::k_no_entity ||
        (!vacuum && !m_bagging.inside(HookRegistry::frame()) && !holds_trash_bag(m_pawn.Get())))
    {
        return;
    }
    m_sync.reported(id, m_now);
    if (m_ask)
    {
        log_warn(k_system, std::format("bin {} was emptied here while bin {} waits for the host", id, m_ask->bin));
        return;
    }
    m_ask = Ask{id, FWeakObjectPtr(bin), m_pawn, FWeakObjectPtr(), false, true};
    log_info(k_system, std::format("this player emptied bin {} ({:.0f}) {} here; asking the host to empty it too", id,
                                   before, vacuum ? "with the vacuum gun" : "into the bag"));
}

void BinShare::on_state(const core::BinStateMsg& msg)
{
    if (!m_running)
    {
        return;
    }
    const core::BinLevel level{msg.capacity, msg.full};
    m_sync.on_host(msg.bin, level, m_now);
    UObject* bin = m_entities ? m_entities->actor(msg.bin) : nullptr;
    if (!is_bin(bin))
    {
        return;
    }
    if (!core::same_level(bin_level(bin), level))
    {
        apply_level(bin, msg.bin, level, "set");
    }
}

// The fill mesh is picked in OnTrashBinCapacityUpdated, which the native call should fire; if it didn't, the
// mod runs it with the native's percent, or the bin's own percent when the native turned the change down.
void BinShare::apply_level(UObject* bin, core::NetId id, const core::BinLevel& level, const char* how)
{
    const core::BinLevel before = bin_level(bin);
    const std::string look = bin_look(bin);
    core::ScopedSet applying(m_applying, true);
    m_redrawn = false;
    const auto native = set_bin_level(bin, level);
    const float percent = native.value_or(bin_percent(bin, level.capacity));
    bool by_mod = false;
    if (!m_redrawn)
    {
        by_mod = redraw_bin(bin, level.capacity, percent);
    }
    const bool game_redrew = m_redrawn && !by_mod;
    applying.restore();
    const std::string after = bin_look(bin);
    log_info(k_system, std::format("bin {} {} to the host's {} (was {} here, now {}); percent {:.1f} ({}), redrawn {}, "
                                   "fill mesh {} to {}",
                                   id, how, bin_level_text(level), bin_level_text(before),
                                   bin_level_text(bin_level(bin)), percent, native ? "the game's" : "worked out",
                                   game_redrew ? "by the game" : (by_mod ? "by the mod" : "no"),
                                   look.empty() ? "-" : look, after.empty() ? "-" : after));
}

void BinShare::on_remote_fill(core::PlayerId from, const core::BinFillMsg& msg)
{
    if (!m_running)
    {
        return;
    }
    UObject* bin = m_entities ? m_entities->actor(msg.bin) : nullptr;
    if (!is_bin(bin))
    {
        log_warn(k_system, std::format("player {} filled bin {}, which this game doesn't have", from, msg.bin));
        return;
    }
    const core::BinLevel before = bin_level(bin);
    fill_bin(bin, msg.amount, msg.ignore_limit);
    m_poll.reset();
    log_info(k_system, std::format("player {} put {:.0f} into bin {}: {} to {}", from, msg.amount, msg.bin,
                                   bin_level_text(before), bin_level_text(bin_level(bin))));
}

core::ActionReply BinShare::on_empty(core::PlayerId from, core::NetId id)
{
    UObject* bin = m_running && m_entities ? m_entities->actor(id) : nullptr;
    if (!is_bin(bin))
    {
        return core::ActionReply{core::ActionStatus::Denied, {}, {}};
    }
    const core::BinLevel before = bin_level(bin);
    if (before.capacity <= 0.f)
    {
        log_info(k_system, std::format("player {} wanted to empty bin {}, which is already empty", from, id));
        return core::ActionReply{core::ActionStatus::Denied, {}, {}};
    }
    empty_bin(bin);
    m_poll.reset();
    ++m_emptied;
    log_info(k_system, std::format("player {} emptied bin {} ({}); the bag is made in their game", from, id,
                                   bin_level_text(before)));
    return core::ActionReply{
        core::ActionStatus::Accepted, core::encode(core::BinStateMsg{id, before.capacity, before.full}), {}};
}

void BinShare::on_empty_answer(const core::ActionOutcome& outcome)
{
    const std::optional<Ask> ask = std::exchange(m_ask, std::nullopt);
    if (!ask || !m_running)
    {
        return;
    }
    if (ask->done)
    {
        if (outcome.status == core::ActionStatus::Accepted)
        {
            ++m_emptied;
            log_info(k_system, std::format("the host emptied bin {} too", ask->bin));
        }
        else
        {
            log_warn(k_system,
                     std::format("the host did not empty bin {} ({}); it is put back to the host's level", ask->bin,
                                 outcome.status == core::ActionStatus::TimedOut ? "no answer" : "already empty there"));
        }
        return;
    }
    if (outcome.status != core::ActionStatus::Accepted)
    {
        const bool late = outcome.status == core::ActionStatus::TimedOut;
        log_info(k_system, std::format("bin {} not emptied: {}", ask->bin,
                                       late ? "the host did not answer" : "it was emptied already"));
        if (!late)
        {
            m_notices.add("This bin was already emptied", core::ToastKind::Warning);
        }
        return;
    }
    UObject* bin = ask->actor.Get();
    UObject* pawn = ask->pawn.Get();
    if (!is_bin(bin) || !pawn)
    {
        log_warn(k_system, std::format("bin {} was emptied on the host but is gone here; no bag", ask->bin));
        return;
    }
    // The host's level may already have arrived as empty, and the click only empties a bin with trash in it.
    const auto decoded = core::decode(outcome.data);
    const auto* was = decoded ? std::get_if<core::BinStateMsg>(&*decoded) : nullptr;
    if (was && bin_level(bin).capacity <= 0.f)
    {
        write_bin_level(bin, core::BinLevel{was->capacity, was->full});
    }
    core::ScopedSet passing(m_passing, true);
    const bool clicked = click_bin(bin, pawn, ask->component.Get());
    passing.restore();
    m_sync.reported(ask->bin, m_now);
    ++m_emptied;
    log_info(k_system, std::format("the host emptied bin {} for this player{}", ask->bin,
                                   clicked ? "; the bag is made here and shared as litter" : ", but the click failed"));
}

} // namespace gsscoop::game
