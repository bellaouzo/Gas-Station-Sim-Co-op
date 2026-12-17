#include "BeltCopies.h"

#include "CashRegister.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/items/ItemActors.h"

#include <iterator>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr auto k_cat = core::LogCat::Checkout;

void set_hidden(UObject* actor, bool hidden)
{
    FunctionCall call(actor, STR("SetActorHiddenInGame"));
    if (call.set<bool>("bNewHidden", hidden))
    {
        call.invoke();
    }
}

void set_scale(UObject* actor, float scale)
{
    FunctionCall call(actor, STR("SetActorScale3D"));
    if (call.set<core::Vec3>("NewScale3D", core::Vec3{scale, scale, scale}))
    {
        call.invoke();
    }
}

} // namespace

void BeltCopies::apply(const core::BeltChange& change)
{
    switch (change.kind)
    {
    case core::BeltChange::Kind::Add: {
        const Key key{change.player, change.slot};
        remove(key);
        Copy& copy = m_copies[key];
        copy.product = change.product;
        copy.scale = change.scale;
        break;
    }
    case core::BeltChange::Kind::Remove:
        remove(Key{change.player, change.slot});
        break;
    case core::BeltChange::Kind::Clear:
        for (auto it = m_copies.begin(); it != m_copies.end();)
        {
            auto next = std::next(it);
            if (it->first.first == change.player)
            {
                remove(it->first);
            }
            it = next;
        }
        break;
    }
}

void BeltCopies::push(core::PlayerId player, const core::BeltItemPose& pose, std::uint32_t seq, double time, double now)
{
    auto it = m_copies.find(Key{player, pose.slot});
    if (it == m_copies.end())
    {
        return;
    }
    it->second.motion.push(core::PlayerTransform{player, seq, time, core::Pose{pose.pos, pose.rot, {}}}, now);
    it->second.flags = pose.flags;
}

void BeltCopies::update(UWorld* world, double now)
{
    for (auto& [key, copy] : m_copies)
    {
        const auto pose = copy.motion.sample(now);
        if (!pose)
        {
            continue; // nothing heard yet, so nowhere to put it
        }
        UObject* actor = copy.actor.Get();
        if (!live_actor(actor))
        {
            if (copy.spawn_failed || !world)
            {
                continue;
            }
            actor = spawn(world, copy, *pose);
            if (!actor)
            {
                copy.spawn_failed = true;
                continue;
            }
            trace(k_cat, cash::k_system, "player {}: showing {} on the counter", key.first,
                  short_class_name(copy.product));
        }
        copy.placement.place(actor, *pose, now); // most copies lie still on the counter
        const bool hidden = (copy.flags & core::k_belt_hidden) != 0;
        if (hidden != copy.hidden)
        {
            set_hidden(actor, hidden);
            copy.hidden = hidden;
        }
    }
}

UObject* BeltCopies::spawn(UWorld* world, Copy& copy, const core::Pose& pose)
{
    UObject* actor = m_spawner.spawn(world, copy.product, pose);
    if (!actor)
    {
        return nullptr;
    }
    // Only to look at: it must not fall, block anyone, or be picked up and sold.
    set_remote_controlled(actor, true);
    FunctionCall no_use(actor, STR("SetAllowInteraction"));
    if (no_use.set<bool>("bAllow", false))
    {
        no_use.invoke();
    }
    set_scale(actor, copy.scale);
    copy.actor = FWeakObjectPtr(actor);
    copy.placement.reset();
    copy.hidden = false;
    return actor;
}

void BeltCopies::remove(const Key& key)
{
    auto it = m_copies.find(key);
    if (it == m_copies.end())
    {
        return;
    }
    if (live_actor(it->second.actor.Get()))
    {
        destroy_actor(it->second.actor);
    }
    m_copies.erase(it);
}

void BeltCopies::clear()
{
    while (!m_copies.empty())
    {
        remove(m_copies.begin()->first);
    }
}

} // namespace gsscoop::game
