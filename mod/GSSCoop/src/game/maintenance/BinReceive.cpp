// The part of BinShare that handles hooks, messages and actions.
#include "BinShare.h"
#include "core/Bytes.h"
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

// A bin counts trash inside the thrower's Item:UseItem (interaction.md, flows G, H, J). Any other overlap
// is a copy another player threw or the litter sync placed, and that player's game already counted it.
bool BinShare::blocks_overlap(UObject* bin)
{
    if (!m_running || m_using > 0 || bin_id(bin) == core::k_no_entity)
    {
        return false;
    }
    if (m_blocked++ == 0)
    {
        log_info(k_system, "a bin overlap outside this player's throw was skipped; only throws fill bins");
    }
    return true;
}

void BinShare::on_fill(HookCall& call)
{
    if (!m_running || host() || m_applying || m_using == 0)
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

bool BinShare::on_empty_click(HookCall& call)
{
    if (!m_running || host() || m_passing)
    {
        return false;
    }
    UObject* bin = call.self();
    const core::NetId id = bin_id(bin);
    UObject* pawn = call.get<UObject*>("Pawn").value_or(nullptr);
    if (id == core::k_no_entity || !holds_trash_bag(pawn) || bin_level(bin).capacity <= 0.f)
    {
        return false; // not an emptying; the game shows its own hint
    }
    if (!m_ask)
    {
        m_ask = Ask{id, FWeakObjectPtr(bin), FWeakObjectPtr(pawn),
                    FWeakObjectPtr(call.get<UObject*>("UPrimitiveComponent").value_or(nullptr)), false};
        log_info(k_system, std::format("asking the host to empty bin {}", id));
    }
    return true;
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
    const core::BinLevel before = bin_level(bin);
    if (core::same_level(before, level))
    {
        return;
    }
    m_applying = true;
    set_bin_level(bin, level);
    m_applying = false;
    log_info(k_system, std::format("bin {} set to the host's {} (was {} here, now {})", msg.bin, bin_level_text(level),
                                   bin_level_text(before), bin_level_text(bin_level(bin))));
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
    m_next_poll = 0.0;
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
    m_next_poll = 0.0;
    ++m_emptied;
    log_info(k_system, std::format("player {} emptied bin {} ({}); the bag is made in their game", from, id,
                                   bin_level_text(before)));
    return core::ActionReply{core::ActionStatus::Accepted,
                             core::encode(core::Message{core::BinStateMsg{id, before.capacity, before.full}}),
                             {}};
}

void BinShare::on_empty_answer(const core::ActionOutcome& outcome)
{
    const std::optional<Ask> ask = std::exchange(m_ask, std::nullopt);
    if (!ask || !m_running)
    {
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
    m_passing = true;
    const bool clicked = click_bin(bin, pawn, ask->component.Get());
    m_passing = false;
    m_sync.reported(ask->bin, m_now);
    ++m_emptied;
    log_info(k_system, std::format("the host emptied bin {} for this player{}", ask->bin,
                                   clicked ? "; the bag is made here and shared as litter" : ", but the click failed"));
}

} // namespace gsscoop::game
