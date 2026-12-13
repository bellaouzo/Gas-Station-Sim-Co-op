#include "ToolPartPool.h"

#include "game/engine/ReplicaSpawn.h"
#include "ToolMeshes.h"

#include <algorithm>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

std::string part_key(const core::ToolPart& part)
{
    return (part.skeletal ? "s|" : "m|") + part.mesh;
}

} // namespace

ToolCopyPart ToolPartPool::take(UWorld* world, const core::ToolPart& part, bool& fresh)
{
    std::erase_if(m_kept, [](const Kept& k) { return !k.copy.actor.Get(); });
    const std::string key = part_key(part);
    // The newest first: it was put away last and most likely plays what is wanted.
    auto it = std::find_if(m_kept.rbegin(), m_kept.rend(),
                           [&](const Kept& k) { return k.key == key && k.copy.anim == part.anim; });
    if (it == m_kept.rend())
    {
        it = std::find_if(m_kept.rbegin(), m_kept.rend(), [&](const Kept& k) { return k.key == key; });
    }
    if (it != m_kept.rend())
    {
        ToolCopyPart copy = std::move(it->copy);
        m_kept.erase(std::next(it).base());
        show_part(copy.actor.Get(), part.skeletal, true);
        fresh = false;
        return copy;
    }
    fresh = true;
    return ToolCopyPart{FWeakObjectPtr(spawn_part(world, part)), std::string()};
}

void ToolPartPool::give_back(ToolCopyPart& copy, const core::ToolPart& part)
{
    UObject* actor = copy.actor.Get();
    if (!actor)
    {
        copy = {};
        return;
    }
    if (m_kept.size() >= k_max_kept)
    {
        destroy_actor(m_kept.front().copy.actor);
        m_kept.erase(m_kept.begin());
    }
    show_part(actor, part.skeletal, false);
    m_kept.push_back(Kept{part_key(part), std::move(copy)});
    copy = {};
}

void ToolPartPool::clear()
{
    for (Kept& k : m_kept)
    {
        destroy_actor(k.copy.actor);
    }
    m_kept.clear();
}

} // namespace gsscoop::game
