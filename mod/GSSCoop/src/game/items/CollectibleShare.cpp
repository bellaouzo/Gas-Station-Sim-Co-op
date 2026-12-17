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
constexpr const char* k_click = "/CollectibleItems/Blueprints/Base_CollectibleCard_BP.Base_CollectibleCard_BP_C:"
                                "SimpleInteraction";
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

void CollectibleShare::install(HookRegistry& hooks)
{
    hooks.block(k_click, k_system, [this](HookCall& call) { return on_click(call); });
    m_actions.handle(core::k_action_take_collectible,
                     [this](core::PlayerId from, core::NetId, auto args) { return on_take(from, args); });
    m_shop.install(hooks);
}

void CollectibleShare::routes(SyncRouter& router)
{
    router.on<core::CollectiblesTakenMsg>(
        [this](SyncContext&, core::PlayerId, const core::CollectiblesTakenMsg& m) { on_list(m); });
}

void CollectibleShare::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
    m_now = ctx.now;
    m_shop.start(ctx.role, ctx.now);
}

void CollectibleShare::stop()
{
    SyncSystem::stop();
    m_shop.stop();
    m_sync.reset();
    m_cards.clear();
    m_clicks.clear();
    m_answers.clear();
    m_card_grants.clear();
    m_noted.clear();
    m_seen.clear();
    m_manager = FWeakObjectPtr();
    m_scan.reset();
    m_poll.reset();
    m_reapply.reset();
    m_apply = false;
    m_active = false;
    m_dirty = false;
    m_had_list = false;
    m_read_world = false;
    m_replaying = false;
    m_from_clients = 0;
    m_removed = 0;
}

void CollectibleShare::tick(SyncContext& ctx)
{
    m_now = ctx.now;
    m_active = m_running && (m_role == core::Role::Host || ctx.session.active());
    m_shop.tick(ctx, m_active);
    if (!m_active)
    {
        return;
    }
    for (const Answer& answer : std::exchange(m_answers, {}))
    {
        finish(answer);
    }
    send(ctx);
    if (m_scan.due(ctx.now))
    {
        scan();
    }
    if (m_poll.due(ctx.now) && m_local.game_loading(ctx.now) != true)
    {
        poll_removed();
        // Applied when the list changed, and now and then for a card whose level streamed in since.
        const bool again = m_reapply.due(ctx.now);
        if (m_role == core::Role::Client && (m_apply || again))
        {
            m_apply = false;
            apply();
        }
    }
    if (m_dirty && m_role == core::Role::Host)
    {
        m_dirty = false;
        ctx.out.broadcast(core::CollectiblesTakenMsg{m_sync.taken()});
    }
}

void CollectibleShare::scan()
{
    std::vector<UObject*> found;
    find_all_of(k_card_class, found);
    for (UObject* card : found)
    {
        // Placed in a level, so every machine has it under the same path.
        if (!live_actor(card) || !card->HasAnyFlags(RF_WasLoaded))
        {
            continue;
        }
        const std::string path = narrow(card->GetPathName());
        if (!m_cards.contains(path) && !m_sync.is_taken(path))
        {
            m_cards[path] = class_path(card);
            if (log_on(core::LogCat::Items))
            {
                log_verbose(k_system, std::format("watching the collectible card {}", card_name(path)));
            }
        }
    }
}

// A new manager is a new world: the host's list starts again from it, and a client's first read is the save
// it loaded, not pickups.
void CollectibleShare::poll_removed()
{
    UObject* manager = card_manager();
    if (!manager)
    {
        return;
    }
    if (manager != m_manager.Get())
    {
        m_manager = FWeakObjectPtr(manager);
        m_read_world = false;
        m_apply = true;
        m_seen.clear();
        if (m_role == core::Role::Host)
        {
            m_sync.reset();
        }
    }
    const bool first = !m_read_world;
    m_read_world = true;
    if (m_role == core::Role::Host)
    {
        poll_host(removed_cards(manager), first);
        return;
    }
    for (const std::string& card : removed_cards(manager))
    {
        const auto it = m_cards.find(card);
        if (!m_seen.insert(card).second || first || it == m_cards.end() || m_sync.is_taken(card) ||
            m_sync.asking(card, m_now) || card_actor(card))
        {
            continue;
        }
        // Its pickup ran here without the host: the click hook missed it. The host is told afterwards.
        m_clicks.push_back(Click{core::CollectibleTake{card, it->second}, false});
        m_cards.erase(it);
        log_info(k_system, std::format("this player picked up the collectible card {} without asking the host; "
                                       "telling it now",
                                       card_name(card)));
    }
}

void CollectibleShare::poll_host(const std::vector<std::string>& removed, bool first)
{
    const std::vector<std::string> fresh = m_sync.add_all(removed);
    if (fresh.empty())
    {
        return;
    }
    m_dirty = true;
    if (first)
    {
        log_info(k_system, std::format("{} collectible card(s) were picked up in this world before", fresh.size()));
        return;
    }
    for (const std::string& card : fresh)
    {
        m_cards.erase(card);
        log_info(k_system, std::format("the host picked up the collectible card {}", card_name(card)));
    }
}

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

void CollectibleShare::on_list(const core::CollectiblesTakenMsg& msg)
{
    if (!m_running || m_role != core::Role::Client)
    {
        return;
    }
    std::size_t gone = 0;
    m_apply = true;
    for (const std::string& card : m_sync.add_all(msg.cards))
    {
        if (!m_sync.asking(card, m_now) && remove_here(card))
        {
            ++gone;
        }
    }
    if (gone > 0 && m_had_list)
    {
        m_notices.add("Another player found a collectible card");
    }
    m_had_list = true;
}

void CollectibleShare::apply()
{
    UObject* manager = card_manager();
    if (!manager)
    {
        return;
    }
    const std::vector<std::string> here = removed_cards(manager);
    for (const std::string& card : m_sync.taken())
    {
        if (m_sync.asking(card, m_now))
        {
            continue;
        }
        remove_here(card);
        if (std::find(here.begin(), here.end(), card) == here.end() && add_removed(manager, card) &&
            m_noted.insert(card).second)
        {
            log_verbose(k_system, std::format("noted the collectible card {} as picked up here", card_name(card)));
        }
    }
}

bool CollectibleShare::remove_here(const std::string& card)
{
    m_cards.erase(card);
    UObject* actor = card_actor(card);
    if (!actor)
    {
        return false;
    }
    static_cast<AActor*>(actor)->K2_DestroyActor();
    ++m_removed;
    log_info(k_system, std::format("removed the collectible card {} here", card_name(card)));
    return true;
}

core::ActionReply CollectibleShare::on_take(core::PlayerId from, std::span<const std::uint8_t> args)
{
    const auto take = core::decode_take(args);
    if (!take || !take->valid())
    {
        return {core::ActionStatus::BadArgs, {}, std::nullopt};
    }
    const auto refuse = [&](core::CardRefusal why) {
        log_info(k_system, std::format("player {} picked up the collectible card {}; refused: {}", from,
                                       card_name(take->card), core::card_refusal_text(why)));
        return core::ActionReply{core::ActionStatus::Denied, core::encode_card_refusal(why), std::nullopt};
    };
    if (!m_running || m_role != core::Role::Host)
    {
        return refuse(core::CardRefusal::None);
    }
    UObject* manager = card_manager();
    m_dirty = !m_sync.add_all(removed_cards(manager)).empty() || m_dirty;
    if (m_sync.is_taken(take->card))
    {
        return refuse(core::CardRefusal::Taken);
    }
    UObject* actor = card_actor(take->card);
    if (!actor && !core::is_card_path(take->card))
    {
        return refuse(core::CardRefusal::NotACard);
    }
    std::string card_class = actor ? class_path(actor) : take->card_class;
    m_sync.take(take->card);
    m_dirty = true;
    if (!add_removed(manager, take->card))
    {
        log_warn(k_system, "could not add the card to this world's RemovedCards; a save now still has it");
    }
    remove_here(take->card);
    m_card_grants.emplace_back(from, std::vector<core::TrunkItem>{core::TrunkItem{std::move(card_class), 1}});
    ++m_from_clients;
    log_info(k_system, std::format("player {} picked up the collectible card {}; it is gone for everyone", from,
                                   card_name(take->card)));
    m_notices.add("Another player found a collectible card");
    return {};
}

std::vector<std::pair<core::PlayerId, std::vector<core::TrunkItem>>> CollectibleShare::take_card_grants()
{
    auto out = std::exchange(m_card_grants, {});
    for (auto& grant : m_shop.take_grants())
    {
        out.push_back(std::move(grant));
    }
    return out;
}

void CollectibleShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (m_running)
    {
        ctx.out.to_player(id, core::CollectiblesTakenMsg{m_sync.taken()});
    }
}

std::string CollectibleShare::dump() const
{
    const std::string shop = m_shop.dump();
    return std::format("collectible cards: {} taken, {} lying here, {} asked, {} removed here, {} from clients{}{}",
                       m_sync.taken().size(), m_cards.size(), m_clicks.size(), m_removed, m_from_clients,
                       shop.empty() ? "" : "; ", shop);
}

} // namespace gsscoop::game
