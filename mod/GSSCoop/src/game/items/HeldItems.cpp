#include "HeldItems.h"

#include "game/engine/ActorRead.h"
#include "game/engine/HookRegistry.h"

#include <Unreal/UObject.hpp>

#include <algorithm>

namespace gsscoop::game
{

using namespace RC::Unreal;

void HeldItems::install(HookRegistry& hooks)
{
    // Picking up a lying product never shows where it lay, so remember it before the click runs.
    // Taking one off a shelf clicks the shelf, not a product, so it is never marked from_world.
    hooks.pre("/Script/GSS2.Item:SimpleInteraction", "items", [this](HookCall& call) {
        UObject* self = call.self();
        if (m_running && item_exists(self) && m_actors.is_shared(self))
        {
            m_clicked = FWeakObjectPtr(self);
            m_clicked_at = actor_location(self);
        }
    });
}

void HeldItems::start()
{
    stop();
    m_running = true;
}

void HeldItems::stop()
{
    m_running = false;
    m_owned.clear();
    m_hand = FWeakObjectPtr();
    m_holding = false;
    m_clicked = FWeakObjectPtr();
}

void HeldItems::poll(UObject* pawn, double now, const std::function<core::NetId(UObject*)>& id_of)
{
    if (!m_running)
    {
        return;
    }
    UObject* hand = pawn ? m_actors.in_hand(pawn) : nullptr;
    const bool changed = hand ? (!m_holding || m_hand.Get() != hand) : m_holding;
    if (changed)
    {
        if (m_holding)
        {
            released(m_hand.Get(), now);
        }
        if (hand)
        {
            picked(hand, id_of);
        }
        m_hand = hand ? FWeakObjectPtr(hand) : FWeakObjectPtr();
        m_holding = hand != nullptr;
    }
    for (auto& o : m_owned)
    {
        if (o.gone)
        {
            continue;
        }
        UObject* obj = o.actor.Get();
        if (!item_exists(obj))
        {
            o.gone = true;
            continue;
        }
        o.pose = item_pose(obj);
        if (o.phase == core::ItemPhase::Moving && o.rest.sample(now, o.pose.pos, o.pose.rot))
        {
            o.phase = core::ItemPhase::Resting;
        }
    }
}

void HeldItems::picked(UObject* actor, const std::function<core::NetId(UObject*)>& id_of)
{
    for (auto& o : m_owned)
    {
        if (!o.gone && o.actor.Get() == actor)
        {
            o.phase = core::ItemPhase::Held;  // caught again before it came to rest
            return;
        }
    }
    OwnedItem o;
    o.actor = FWeakObjectPtr(actor);
    o.id = id_of(actor);
    o.item_class = class_path(actor);
    o.pose = item_pose(actor);
    if (m_clicked.Get() == actor)
    {
        o.from_world = true;
        o.origin = m_clicked_at;
    }
    m_clicked = FWeakObjectPtr();
    m_owned.push_back(std::move(o));
}

void HeldItems::released(UObject* actor, double now)
{
    for (auto& o : m_owned)
    {
        if (o.gone || o.phase != core::ItemPhase::Held)
        {
            continue;
        }
        UObject* obj = o.actor.Get();
        if (actor && obj != actor)
        {
            continue;
        }
        if (!item_exists(obj))
        {
            o.gone = true;  // put on a shelf
            return;
        }
        o.phase = core::ItemPhase::Moving;
        o.pose = item_pose(obj);
        o.rest.start(now, o.pose.pos, o.pose.rot);
        return;
    }
}

OwnedItem* HeldItems::find(core::NetId id)
{
    auto it = std::find_if(m_owned.begin(), m_owned.end(),
                           [&](const OwnedItem& o) { return !o.done && id != core::k_no_entity && o.id == id; });
    return it == m_owned.end() ? nullptr : &*it;
}

OwnedItem* HeldItems::find_token(std::uint32_t token)
{
    auto it = std::find_if(m_owned.begin(), m_owned.end(),
                           [&](const OwnedItem& o) { return !o.done && token != 0 && o.token == token; });
    return it == m_owned.end() ? nullptr : &*it;
}

void HeldItems::give_up(core::NetId id, UObject* pawn)
{
    if (OwnedItem* o = find(id))
    {
        drop(*o, pawn);
        prune();
    }
}

void HeldItems::drop(OwnedItem& item, UObject* pawn)
{
    UObject* obj = item.actor.Get();
    if (obj && pawn && m_actors.in_hand(pawn) == obj)
    {
        drop_from_hand(pawn, obj);
    }
    item.done = true;
}

void HeldItems::adopt(core::NetId id, UObject* actor, double now)
{
    if (find(id) || !item_exists(actor))
    {
        return;
    }
    OwnedItem o;
    o.actor = FWeakObjectPtr(actor);
    o.id = id;
    o.item_class = class_path(actor);
    o.phase = core::ItemPhase::Moving;
    o.reported = core::ItemPhase::Moving;
    o.confirmed = true;
    o.pose = item_pose(actor);
    o.rest.start(now, o.pose.pos, o.pose.rot);
    let_fall(actor);
    m_owned.push_back(std::move(o));
}

bool HeldItems::moves(UObject* actor) const
{
    if (m_holding && m_hand.Get() == actor)
    {
        return true;
    }
    return std::any_of(m_owned.begin(), m_owned.end(),
                       [&](const OwnedItem& o) { return !o.done && o.actor.Get() == actor; });
}

void HeldItems::prune()
{
    std::erase_if(m_owned, [](const OwnedItem& o) { return o.done; });
}

} // namespace gsscoop::game
