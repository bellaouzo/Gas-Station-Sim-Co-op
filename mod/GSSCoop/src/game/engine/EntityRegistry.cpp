#include "EntityRegistry.h"

#include "ActorRead.h"
#include "Log.h"
#include "ObjectLookup.h"

#include <algorithm>
#include <cstdint>
#include <format>
#include <map>
#include <Unreal/AActor.hpp>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UnrealInitializer.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <variant>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// Save-spawned actors land on identical positions on every machine; this only absorbs float noise.
constexpr float k_match_tolerance_cm = 10.f;

bool usable(UObject* obj)
{
    return obj && !obj->IsUnreachable() && !obj->HasAnyInternalFlags(EInternalObjectFlags::PendingKill) &&
           !obj->HasAnyFlags(RF_ClassDefaultObject) && !obj->HasAnyFlags(RF_ArchetypeObject) && obj->IsA<AActor>();
}

std::wstring short_class_name(std::string_view path)
{
    const auto dot = path.rfind('.');
    return widen(dot == std::string_view::npos ? path : path.substr(dot + 1));
}

// FindAllOf for several class names at once. Through the engine's hash tables each FindAllOf is cheap,
// far cheaper than one walk over every object, so those stay. Without the tables every FindAllOf walks
// all objects; then the names share one walk that matches the way FindAllOf does.
std::vector<std::vector<UObject*>> find_all_of_each(const std::vector<std::wstring>& names)
{
    std::vector<std::vector<UObject*>> found(names.size());
    if (names.empty())
    {
        return found;
    }
    if (UnrealInitializer::ShouldUseHashTables())
    {
        for (std::size_t i = 0; i < names.size(); ++i)
        {
            find_all_of(names[i], found[i]);
        }
        return found;
    }
    std::vector<FName> fnames;
    for (const auto& name : names)
    {
        fnames.emplace_back(name);
    }
    std::vector<char> hit(names.size());
    UObjectGlobals::ForEachUObject([&](UObject* obj, int32, int32) {
        UClass* cls = obj ? obj->GetClassPrivate() : nullptr;
        if (!cls)
        {
            return RC::LoopAction::Continue;
        }
        std::fill(hit.begin(), hit.end(), 0);
        bool any = false;
        for (UStruct* s = cls; s; s = s->GetSuperStruct())
        {
            for (std::size_t i = 0; i < fnames.size(); ++i)
            {
                if (!hit[i] && s->GetNamePrivate().Equals(fnames[i]))
                {
                    hit[i] = 1;
                    any = true;
                }
            }
        }
        if (any && UObjectGlobals::IsValidObjectForFindXOf(obj))
        {
            for (std::size_t i = 0; i < hit.size(); ++i)
            {
                if (hit[i])
                {
                    found[i].push_back(obj);
                }
            }
        }
        return RC::LoopAction::Continue;
    });
    return found;
}

core::EntityBindMsg bind_msg(core::NetId id, const core::EntityDesc& d)
{
    return core::EntityBindMsg{id, d.kind, d.key, d.pos};
}

} // namespace

void EntityRegistry::start(core::Role role)
{
    stop();
    m_role = role;
    m_running = true;
}

void EntityRegistry::stop()
{
    m_table.clear();
    m_run.clear();
    m_actors.clear();
    m_index.clear();
    m_outgoing.clear();
    m_tracked.clear();
    m_running = false;
    m_check.reset();
    m_logged_bound = static_cast<std::size_t>(-1);
    m_logged_total = 0;
}

core::NetId EntityRegistry::add(UObject* actor)
{
    if (!m_running || m_role != core::Role::Host || !usable(actor))
    {
        return core::k_no_entity;
    }
    if (const core::NetId known = id_of(actor); known != core::k_no_entity)
    {
        return known;
    }
    core::EntityDesc desc;
    desc.pos = actor_location(actor);
    if (actor->HasAnyFlags(RF_WasLoaded))
    {
        desc.kind = core::EntityKind::Path;
        desc.key = narrow(actor->GetPathName());
    }
    else
    {
        desc.kind = core::EntityKind::Placed;
        desc.key = class_path(actor);
    }
    const core::NetId id = m_table.allocate();
    m_outgoing.push(bind_msg(id, desc));
    m_table.put(id, std::move(desc));
    attach(id, actor);
    return id;
}

void EntityRegistry::set_pos(core::NetId id, const core::Vec3& pos)
{
    if (const core::EntityDesc* d = m_table.desc(id); d && m_role == core::Role::Host)
    {
        core::EntityDesc moved = *d;
        moved.pos = pos;
        m_table.put(id, std::move(moved));
    }
}

std::size_t EntityRegistry::add_all_of(std::wstring_view class_name)
{
    std::vector<UObject*> found;
    find_all_of(std::wstring(class_name), found);
    return add_each(found);
}

std::size_t EntityRegistry::add_each(const std::vector<UObject*>& actors)
{
    const std::size_t before = m_table.size();
    for (UObject* obj : actors)
    {
        add(obj);
    }
    return m_table.size() - before;
}

std::size_t EntityRegistry::track_all_of(std::wstring_view class_name)
{
    if (!m_running || m_role != core::Role::Host)
    {
        return 0;
    }
    m_tracked.emplace_back(class_name);
    return add_all_of(class_name);
}

void EntityRegistry::rescan()
{
    const std::size_t first = m_outgoing.size();
    std::size_t added = 0;
    for (const auto& found : find_all_of_each(m_tracked))
    {
        added += add_each(found);
    }
    if (added == 0)
    {
        return;
    }
    const auto* bind = m_outgoing.at(first).get_if<core::EntityBindMsg>();
    log_info("entities", std::format("{} shared actor(s) appeared mid-session, e.g. '{}'", added,
                                     bind ? bind->key : std::string()));
}

core::MessageList EntityRegistry::snapshot() const
{
    core::MessageList out;
    // in id order, which BindRun checks
    for (const core::NetId id : m_table.ids())
    {
        if (const auto* d = m_table.desc(id))
        {
            out.push(bind_msg(id, *d));
        }
    }
    return out;
}

core::MessageList EntityRegistry::take_outgoing()
{
    return m_outgoing.take();
}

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
    if (m_table.desc(id) && usable(actor))
    {
        attach(id, actor);
    }
}

UObject* EntityRegistry::actor(core::NetId id) const
{
    auto it = m_actors.find(id);
    if (it == m_actors.end())
    {
        return nullptr;
    }
    UObject* obj = it->second.Get();
    return obj && !obj->IsUnreachable() ? obj : nullptr;
}

std::vector<core::NetId> EntityRegistry::ids_where(std::string_view key,
                                                   const std::function<bool(UObject*)>& test) const
{
    return m_index.get(key, [&] {
        std::vector<core::NetId> out;
        for (const core::NetId id : m_table.ids())
        {
            if (UObject* obj = actor(id); obj && test(obj))
            {
                out.push_back(id);
            }
        }
        return out;
    });
}

std::vector<core::NetId> EntityRegistry::ids_of_class(std::wstring_view class_name) const
{
    // The index key, built without an allocation: this runs several times a second per system.
    char key[96] = "class ";
    std::size_t length = 6;
    if (class_name.size() >= sizeof key - length)
    {
        return ids_where("class " + narrow(class_name), [&](UObject* obj) { return is_a(obj, class_name); });
    }
    for (const wchar_t ch : class_name)
    {
        key[length++] = ch < 128 ? static_cast<char>(ch) : '?';
    }
    return ids_where(std::string_view(key, length), [&](UObject* obj) { return is_a(obj, class_name); });
}

core::NetId EntityRegistry::id_of(UObject* actor) const
{
    const core::NetId id = m_table.id_of(handle_of(actor));
    // the address may have been reused by a new object since the bound actor died
    return id != core::k_no_entity && this->actor(id) == actor ? id : core::k_no_entity;
}

void EntityRegistry::attach(core::NetId id, UObject* actor)
{
    if (const core::NetId previous = m_table.id_of(handle_of(actor)); previous != core::k_no_entity && previous != id)
    {
        m_actors.erase(previous);
    }
    m_table.bind(id, handle_of(actor));
    m_actors[id] = FWeakObjectPtr(actor);
    m_index.changed();
    if (log_on(core::LogCat::Entities))
    {
        log_verbose("entities", std::format("{} = {}", id, narrow(actor->GetName())));
    }
}

void EntityRegistry::tick(double now)
{
    if (!m_running || !m_check.due(now))
    {
        return;
    }
    drop_dead();
    if (m_role == core::Role::Host)
    {
        // after drop_dead, so an actor whose level streamed out and back gets a fresh id
        rescan();
    }
    else
    {
        resolve_unbound();
    }
    log_progress();
}

void EntityRegistry::drop_dead()
{
    std::vector<core::NetId> dead;
    for (const auto& [id, weak] : m_actors)
    {
        if (!actor(id))
        {
            dead.push_back(id);
        }
    }
    if (!dead.empty() && m_role == core::Role::Host)
    {
        log_info("entities", std::format("{} shared actor(s) destroyed or unloaded", dead.size()));
    }
    if (!dead.empty())
    {
        m_index.changed();
    }
    for (const core::NetId id : dead)
    {
        m_actors.erase(id);
        if (m_role == core::Role::Host)
        {
            m_table.remove(id);
            m_outgoing.push(core::EntityGoneMsg{id});
        }
        else
        {
            m_table.unbind(id);
        }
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
    if (!usable(obj))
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
        if (usable(obj) && m_table.id_of(handle_of(obj)) == core::k_no_entity && class_path(obj) == key)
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

void EntityRegistry::log_progress()
{
    const std::size_t total = m_table.size();
    const std::size_t bound = m_table.bound_count();
    if (bound == m_logged_bound && total == m_logged_total)
    {
        return;
    }
    m_logged_bound = bound;
    m_logged_total = total;
    if (m_role == core::Role::Host)
    {
        log_info("entities", std::format("sharing {} entities", total));
        return;
    }
    std::string waiting;
    if (const auto unbound = m_table.unbound(); !unbound.empty())
    {
        waiting = std::format("; {} not found locally yet, e.g. '{}'", unbound.size(), m_table.desc(unbound[0])->key);
    }
    log_info("entities", std::format("{} of {} host entities matched to local actors{}", bound, total, waiting));
}

} // namespace gsscoop::game
