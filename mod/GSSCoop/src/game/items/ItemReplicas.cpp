#include "ItemReplicas.h"

#include "game/engine/ActorRead.h"
#include "game/engine/Log.h"
#include "ItemActors.h"

#include <format>
#include <Unreal/AActor.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{

using namespace RC::Unreal;

void ItemReplicas::clear(bool restore)
{
    if (restore)
    {
        for (auto& [id, e] : m_items)
        {
            UObject* obj = e.actor.Get();
            if (e.set_up && e.follows != core::k_no_player && item_exists(obj))
            {
                let_fall(obj);
            }
        }
    }
    m_items.clear();
    m_by_handle.clear();
}

void ItemReplicas::bind(core::NetId id, UObject* actor)
{
    if (id == core::k_no_entity || !actor)
    {
        return;
    }
    forget(id);
    if (const core::NetId previous = id_of(actor); previous != core::k_no_entity)
    {
        forget(previous);
    }
    Entry& e = m_items[id];
    e.actor = FWeakObjectPtr(actor);
    m_by_handle[handle_of(actor)] = id;
}

UObject* ItemReplicas::actor(core::NetId id) const
{
    auto it = m_items.find(id);
    if (it == m_items.end())
    {
        return nullptr;
    }
    UObject* obj = it->second.actor.Get();
    return item_exists(obj) ? obj : nullptr;
}

core::NetId ItemReplicas::id_of(UObject* actor) const
{
    auto it = actor ? m_by_handle.find(handle_of(actor)) : m_by_handle.end();
    if (it == m_by_handle.end())
    {
        return core::k_no_entity;
    }
    // the address may belong to a new object by now
    return this->actor(it->second) == actor ? it->second : core::k_no_entity;
}

UObject* ItemReplicas::spawn_copy(UWorld* world, core::NetId id, const core::ItemRecord& record)
{
    if (UObject* obj = actor(id))
    {
        return obj;
    }
    if (!world)
    {
        return nullptr;
    }
    UObject* obj = m_spawner.spawn(world, record.item_class, core::Pose{record.pos, record.rot, {}});
    if (obj)
    {
        bind(id, obj);
        log_info("items",
                 std::format("spawned item {} ({}) {}", id, short_class_name(record.item_class), describe_item(obj)));
    }
    return obj;
}

void ItemReplicas::destroy(core::NetId id)
{
    auto it = m_items.find(id);
    if (it == m_items.end())
    {
        return;
    }
    if (item_exists(it->second.actor.Get()))
    {
        destroy_actor(it->second.actor);
    }
    forget(id);
}

void ItemReplicas::forget(core::NetId id)
{
    auto it = m_items.find(id);
    if (it == m_items.end())
    {
        return;
    }
    std::erase_if(m_by_handle, [&](const auto& kv) { return kv.second == id; });
    m_items.erase(it);
}

std::vector<core::NetId> ItemReplicas::dead() const
{
    std::vector<core::NetId> out;
    for (const auto& [id, e] : m_items)
    {
        if (!actor(id))
        {
            out.push_back(id);
        }
    }
    return out;
}

void ItemReplicas::taken_over(core::NetId id)
{
    if (auto it = m_items.find(id); it != m_items.end())
    {
        it->second.set_up = false;
        it->second.follows = core::k_no_player;
    }
}

void ItemReplicas::show(core::NetId id, const core::ItemRecord& record)
{
    auto it = m_items.find(id);
    UObject* obj = actor(id);
    if (it == m_items.end() || !obj)
    {
        return;
    }
    Entry& e = it->second;
    const core::Pose pose{record.pos, record.rot, {}};
    if (record.owner == core::k_no_player)
    {
        set_remote_controlled(obj, false);
        place_actor(obj, pose);
        e.follows = core::k_no_player;
        e.set_up = true;
        return;
    }
    if (!e.set_up || e.follows != record.owner)
    {
        e.follows = record.owner;
        e.set_up = true;
        set_up_follow(e, obj, pose);
    }
}

void ItemReplicas::set_up_follow(Entry& e, UObject* obj, const core::Pose& pose)
{
    // A new owner has its own clock and sequence numbers.
    e.motion = core::Interpolator{};
    set_remote_controlled(obj, true);
    place_actor(obj, pose);
    e.poses.heard(m_now);
}

bool ItemReplicas::following(UObject* actor) const
{
    const core::NetId id = id_of(actor);
    const auto it = id == core::k_no_entity ? m_items.end() : m_items.find(id);
    return it != m_items.end() && it->second.follows != core::k_no_player;
}

void ItemReplicas::push(core::NetId id, const core::ItemPose& pose, std::uint32_t seq, double time, double now)
{
    auto it = m_items.find(id);
    if (it == m_items.end() || it->second.follows == core::k_no_player)
    {
        return;
    }
    Entry& e = it->second;
    const core::Pose at{pose.pos, pose.rot, {}};
    if (UObject* obj = e.poses.quiet() ? actor(id) : nullptr)
    {
        log_info("items", std::format("player {} sends item {} again; it follows them", e.follows, id));
        set_up_follow(e, obj, at);
    }
    e.poses.heard(now);
    e.motion.push(core::PlayerTransform{0, seq, time, at}, now);
}

void ItemReplicas::update(double now)
{
    m_now = now;
    for (auto& [id, e] : m_items)
    {
        UObject* obj = e.follows == core::k_no_player ? nullptr : actor(id);
        if (!obj || e.poses.quiet())
        {
            continue;
        }
        if (e.poses.went_quiet(now))
        {
            // The owner's game ended it without a word (a bin, a cleanup), or its packets stopped. A copy
            // left hanging where the last pose put it looks broken, so it drops to the ground instead.
            let_fall(obj);
            log_info("items", std::format("item {} has had no pose from player {} for {:.0f} s; it falls here", id,
                                          e.follows, core::StreamWatch::k_silence));
            continue;
        }
        if (const auto pose = e.motion.sample(now))
        {
            place_actor(obj, *pose);
        }
    }
}

} // namespace gsscoop::game
