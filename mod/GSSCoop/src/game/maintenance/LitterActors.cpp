#include "LitterActors.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "Graffiti.h"

#include <format>
#include <functional>
#include <Unreal/AActor.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// Native classes, subclasses included: litter, full bags, car wash trash; footprints, stains, graffiti.
constexpr const wchar_t* k_classes[] = {L"TrashItemBase", L"DirtyDecal"};

bool exists(UObject* obj)
{
    return live_actor(obj) && !actor_hidden(obj);
}

bool attached(UObject* actor)
{
    FunctionCall get(actor, STR("GetAttachParentActor"));
    return get.invoke() && get.get<UObject*>("ReturnValue").value_or(nullptr) != nullptr;
}

core::Vec3 scale_of(UObject* actor)
{
    FunctionCall get(actor, STR("GetActorScale3D"));
    return get.invoke() ? get.get<core::Vec3>("ReturnValue").value_or(core::Vec3{1.f, 1.f, 1.f})
                        : core::Vec3{1.f, 1.f, 1.f};
}

bool set_scale(UObject* actor, const core::Vec3& scale)
{
    FunctionCall set(actor, STR("SetActorScale3D"));
    return set.set<core::Vec3>("NewScale3D", scale) && set.invoke();
}

bool unit_scale(const core::Vec3& s)
{
    return s.x == 1.f && s.y == 1.f && s.z == 1.f;
}

} // namespace

core::LitterRecord litter_record(UObject* actor)
{
    core::LitterRecord r;
    r.item_class = class_path(actor);
    read_pose(actor, r.pos, r.rot);
    r.scale = scale_of(actor);
    r.decal = read_graffiti(actor);
    return r;
}

core::LitterRecord describe_litter(UObject* actor)
{
    core::LitterRecord r = litter_record(actor);
    if (r.decal)
    {
        find_wall(actor, *r.decal);
    }
    return r;
}

std::vector<core::LitterSeen> LitterActors::scan(const Named& named)
{
    ++m_scan;
    std::vector<core::LitterSeen> out;
    std::vector<UObject*> found;
    for (const wchar_t* name : k_classes)
    {
        found.clear();
        find_all_of(name, found);
        for (UObject* obj : found)
        {
            if (!exists(obj))
            {
                continue;
            }
            const core::EntityHandle h = handle_of(obj);
            const auto [it, added] = m_kept.try_emplace(h);
            Kept& kept = it->second;
            // The weak pointer tells a new actor at a freed address from the one read before.
            const bool same = !added && kept.actor.Get() == obj;
            if (same && kept.scan == m_scan)
            {
                continue;
            }
            kept.scan = m_scan;
            const bool known = named && named(h);
            if (same && known)
            {
                continue;
            }
            core::LitterSeen seen{h, litter_record(obj), !attached(obj)};
            kept.actor = FWeakObjectPtr(obj);
            kept.item_class = seen.record.item_class;
            if (!known)
            {
                out.push_back(std::move(seen));
            }
        }
    }
    std::erase_if(m_kept, [this](const auto& kv) { return kv.second.scan != m_scan; });
    return out;
}

UObject* LitterActors::actor(core::EntityHandle handle) const
{
    auto it = m_kept.find(handle);
    UObject* obj = it == m_kept.end() ? nullptr : it->second.actor.Get();
    return exists(obj) ? obj : nullptr;
}

const std::string* LitterActors::class_of(core::EntityHandle handle) const
{
    const auto it = m_kept.find(handle);
    return it == m_kept.end() ? nullptr : &it->second.item_class;
}

UObject* LitterActors::spawn(UWorld* world, const core::LitterRecord& record)
{
    if (!world)
    {
        return nullptr;
    }
    std::function<void(UObject*)> look;
    if (record.decal)
    {
        look = [&record](UObject* a) { set_graffiti(a, *record.decal); };
    }
    UObject* obj = m_spawner.spawn(world, record.item_class, core::Pose{record.pos, record.rot, {}}, look);
    if (!obj)
    {
        return nullptr;
    }
    // Dennis spawns his graffiti at scale (1, 3, 3), so without this the copy is a third of the size.
    if (!unit_scale(record.scale) && !set_scale(obj, record.scale))
    {
        log_warn("litter",
                 std::format("could not scale the {} copy to ({:.2f}, {:.2f}, {:.2f})",
                             short_class_name(record.item_class), record.scale.x, record.scale.y, record.scale.z));
    }
    if (record.decal && record.decal->has_wall && !add_to_wall(obj, *record.decal))
    {
        log_warn("litter", std::format("no wall here for the graffiti at ({:.0f}, {:.0f}, {:.0f}); painting over "
                                       "this wall will not remove it",
                                       record.pos.x, record.pos.y, record.pos.z));
    }
    m_kept.insert_or_assign(handle_of(obj), Kept{FWeakObjectPtr(obj), record.item_class, m_scan});
    return obj;
}

void LitterActors::destroy(core::EntityHandle handle)
{
    auto it = m_kept.find(handle);
    if (it == m_kept.end())
    {
        return;
    }
    if (exists(it->second.actor.Get()))
    {
        destroy_actor(it->second.actor);
    }
    m_kept.erase(it);
}

} // namespace gsscoop::game
