#include "ToolPartPool.h"

#include "game/engine/FunctionCall.h"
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
    return (part.skeletal ? "s|" : "m|") + part.mesh + "|" + part.anim;
}

void set_hidden(UObject* actor, bool hidden)
{
    FunctionCall call(actor, STR("SetActorHiddenInGame"));
    if (call.set<bool>("bNewHidden", hidden))
    {
        call.invoke();
    }
}

} // namespace

UObject* ToolPartPool::take(UWorld* world, const core::ToolPart& part, bool& fresh)
{
    std::erase_if(m_kept, [](const Kept& k) { return !k.actor.Get(); });
    const std::string key = part_key(part);
    const auto it = std::find_if(m_kept.begin(), m_kept.end(), [&](const Kept& k) { return k.key == key; });
    if (it != m_kept.end())
    {
        UObject* actor = it->actor.Get();
        m_kept.erase(it);
        set_hidden(actor, false);
        fresh = false;
        return actor;
    }
    fresh = true;
    return spawn_part(world, part);
}

void ToolPartPool::give_back(FWeakObjectPtr& actor, const core::ToolPart& part)
{
    UObject* a = actor.Get();
    if (!a)
    {
        actor = FWeakObjectPtr();
        return;
    }
    if (m_kept.size() >= k_max_kept)
    {
        destroy_actor(m_kept.front().actor);
        m_kept.erase(m_kept.begin());
    }
    set_hidden(a, true);
    m_kept.push_back(Kept{part_key(part), actor});
    actor = FWeakObjectPtr();
}

void ToolPartPool::clear()
{
    for (Kept& k : m_kept)
    {
        destroy_actor(k.actor);
    }
    m_kept.clear();
}

} // namespace gsscoop::game
