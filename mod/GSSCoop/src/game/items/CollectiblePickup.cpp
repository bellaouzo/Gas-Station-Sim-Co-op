// A client's own card pickup for CollectibleShare: the click is skipped and asked of the host, and the
// pickup is finished here once the host answers.
#include "CollectibleShare.h"
#include "game/customers/TrunkContents.h"
#include "game/engine/ActorRead.h"
#include "game/engine/CachedObject.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/Notices.h"
#include "game/PlayerActions.h"
#include "RemovedCards.h"

#include <algorithm>
#include <cstdint>
#include <format>
#include <string>
#include <Unreal/AActor.hpp>
#include <Unreal/UObject.hpp>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "items";
constexpr const wchar_t* k_card_class = L"CollectibleCard";

UObject* card_actor(const std::string& card)
{
    UObject* actor = find_object_as<UObject>(widen(card));
    return live_actor(actor) && is_a(actor, k_card_class) ? actor : nullptr;
}

std::string card_name(const std::string& card)
{
    const auto dot = card.rfind('.');
    return dot == std::string::npos ? card : card.substr(dot + 1);
}

} // namespace

bool CollectibleShare::on_click(HookCall& call)
{
    if (m_active && m_role == core::Role::Host)
    {
        // The pickup runs now: its RemovedCards entry is read on the next tick.
        m_poll.reset();
        return false;
    }
    if (!m_active || m_role != core::Role::Client || m_replaying || !live_actor(call.self()))
    {
        return false;
    }
    const std::string card = narrow(call.self()->GetPathName());
    if (m_sync.is_taken(card))
    {
        remove_here(card);
        return true;
    }
    if (m_sync.ask(card, m_now))
    {
        m_clicks.push_back(Click{core::CollectibleTake{card, class_path(call.self())}, true});
        log_info(k_system,
                 std::format("this player clicked the collectible card {}; asking the host", card_name(card)));
    }
    return true;
}

void CollectibleShare::send(SyncContext& ctx)
{
    for (Click& click : std::exchange(m_clicks, {}))
    {
        if (!click.replay)
        {
            m_sync.ask(click.take.card, ctx.now);
        }
        m_actions.request(ctx, core::k_action_take_collectible, core::k_no_entity, core::encode_take(click.take),
                          [this, click](const core::ActionOutcome& outcome) {
                              m_answers.push_back(
                                  Answer{click, outcome.status, core::decode_card_refusal(outcome.data)});
                          });
    }
}

void CollectibleShare::finish(const Answer& answer)
{
    const std::string& card = answer.click.take.card;
    const std::string name = card_name(card);
    m_sync.answered(card);
    if (answer.status == core::ActionStatus::TimedOut)
    {
        log_info(k_system, std::format("the host didn't answer about the collectible card {}; it stays here", name));
        return;
    }
    if (answer.status == core::ActionStatus::Denied && answer.why == core::CardRefusal::Taken)
    {
        m_sync.take(card);
        m_apply = true;
        if (answer.click.replay)
        {
            remove_here(card);
            m_notices.add("Another player picked up that card first", core::ToastKind::Warning);
        }
        log_info(k_system, std::format("the host says the collectible card {} was already taken", name));
        return;
    }
    if (answer.status == core::ActionStatus::Accepted)
    {
        m_sync.take(card);
        m_apply = true;
        log_info(k_system, std::format("the host gave this player the collectible card {}", name));
    }
    else
    {
        log_warn(k_system, std::format("the host refused the collectible card {} ({}); this player keeps it anyway",
                                       name, core::card_refusal_text(answer.why)));
    }
    if (answer.click.replay)
    {
        pick_up_here(answer.click);
    }
}

// The card's own pickup, skipped at the click: the card, its popup and sound, RemovedCards, the actor gone.
void CollectibleShare::pick_up_here(const Click& click)
{
    UObject* character = m_local.character(m_now);
    UObject* actor = card_actor(click.take.card);
    if (actor && character)
    {
        m_replaying = true;
        FunctionCall pick(actor, STR("SimpleInteraction"));
        const bool ok = pick.set<UObject*>("Pawn", character) && pick.invoke();
        m_replaying = false;
        if (ok && !live_actor(actor))
        {
            m_cards.erase(click.take.card);
            return;
        }
    }
    // The card's level isn't here any more: the card alone, without the popup.
    UObject* collection = character ? field_object(character, STR("CollectiblesItemsInventory")) : nullptr;
    const std::size_t given = give_cards(collection, {core::TrunkItem{click.take.card_class, 1}}, m_card_classes);
    add_removed(card_manager(), click.take.card);
    remove_here(click.take.card);
    if (given == 0)
    {
        log_warn(k_system,
                 std::format("could not give this player the collectible card {}", card_name(click.take.card)));
    }
}

} // namespace gsscoop::game
