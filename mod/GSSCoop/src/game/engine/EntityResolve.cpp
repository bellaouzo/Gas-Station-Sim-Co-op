// EntityRegistry on a client: the host's binds, and matching them to local actors.
#include "ActorRead.h"
#include "EntityRegistry.h"
#include "EntityScan.h"
#include "Log.h"
#include "ObjectLookup.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <map>
#include <optional>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// Save-spawned actors land on identical positions on every machine; this only absorbs float noise.
constexpr float k_match_tolerance_cm = 10.f;

std::wstring short_class_name(std::string_view path)
{
    const auto dot = path.rfind('.');
    return widen(dot == std::string_view::npos ? path : path.substr(dot + 1));
}

} // namespace

void EntityRegistry::on_bind(const core::EntityBindMsg& bind)
{
    if (!m_running)
    {
        return;
    }
    m_run.bound(bind.id, m_table.size() + (m_table.desc(bind.id) ? 0 : 1));
    // A resync sends every bind again; unbinding a live match would leave the id without an actor until the
    // next resolve, so messages for it in between would be dropped.
    const core::EntityDesc* known = m_table.desc(bind.id);
    if (known && actor(bind.id) && core::same_desc(*known, core::EntityDesc{bind.kind, bind.key, bind.pos}))
    {
        return;
    }
    m_table.unbind(bind.id);
    m_actors.erase(bind.id);
    m_index.changed();
    m_table.put(bind.id, core::EntityDesc{bind.kind, bind.key, bind.pos});
    m_check.reset(); // resolve on the next tick, batched with the rest of the snapshot
}

void EntityRegistry::on_gone(core::NetId id)
{
    m_table.remove(id);
    m_actors.erase(id);
    m_index.changed();
}

void EntityRegistry::on_synced(std::uint32_t count)
{
    if (!m_running)
    {
        return;
    }
    const auto extra = m_run.finish(m_table.ids(), count);
    if (!extra)
    {
        log_warn("entities", std::format("the host resent {} entities but they didn't arrive as one list; "
                                         "keeping the ones it didn't name",
                                         count));
        return;
    }
    const std::string examples = extra->empty() ? "" : ", e.g. " + core::kinds_and_ids(m_table, *extra, 3);
    for (const core::NetId id : *extra)
    {
        on_gone(id);
    }
    log_info("entities", std::format("resync: the host has {} entities; dropped {} it doesn't have{}", count,
                                     extra->size(), examples));
}

void EntityRegistry::bind_local(core::NetId id, UObject* actor)
{
    if (m_table.desc(id) && usable_actor(actor))
    {
        attach(id, actor);
    }
}

bool EntityRegistry::resolve(core::NetId id)
{
    const auto* d = m_table.desc(id);
    if (!d || d->kind != core::EntityKind::Path)
    {
        return false;
    }
    UObject* obj = find_object_as<UObject>(widen(d->key));
    if (!usable_actor(obj))
    {
        return false;
    }
    attach(id, obj);
    return true;
}

void EntityRegistry::resolve_unbound()
{
    std::map<std::string, std::vector<core::NetId>> placed;
    for (const core::NetId id : m_table.unbound())
    {
        const auto* d = m_table.desc(id);
        if (d && d->kind == core::EntityKind::Placed)
        {
            placed[d->key].push_back(id);
        }
        else
        {
            resolve(id);
        }
    }
    std::vector<std::wstring> names;
    for (const auto& [key, ids] : placed)
    {
        names.push_back(short_class_name(key));
    }
    const auto found = find_all_of_each(names);
    std::size_t i = 0;
    for (const auto& [key, ids] : placed)
    {
        resolve_placed(key, ids, found[i++]);
    }
}

void EntityRegistry::resolve_placed(const std::string& key, const std::vector<core::NetId>& ids,
                                    const std::vector<UObject*>& found)
{
    std::vector<UObject*> objs;
    std::vector<core::Vec3> positions;
    for (UObject* obj : found)
    {
        if (usable_actor(obj) && m_table.id_of(handle_of(obj)) == core::k_no_entity && class_path(obj) == key)
        {
            objs.push_back(obj);
            positions.push_back(actor_location(obj));
        }
    }
    for (const core::NetId id : ids)
    {
        const auto* d = m_table.desc(id);
        const auto hit = d ? core::match_placed(d->pos, positions, k_match_tolerance_cm) : std::nullopt;
        if (!hit)
        {
            continue;
        }
        attach(id, objs[*hit]);
        objs.erase(objs.begin() + static_cast<std::ptrdiff_t>(*hit));
        positions.erase(positions.begin() + static_cast<std::ptrdiff_t>(*hit));
    }
}

} // namespace gsscoop::game
