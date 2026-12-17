#include "FieldMirror.h"

#include "game/engine/EntityRegistry.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/PropertyText.h"
#include "MirrorTables.h"

#include <format>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/UFunction.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "mirror";

} // namespace

void FieldMirror::install(HookRegistry& hooks)
{
    for (std::uint16_t i = 0; i < field_entries().size(); ++i)
    {
        if (const char* path = field_entries()[i].changed_by)
        {
            hooks.post(path, k_system, [this, i](HookCall&) {
                if (m_running && m_role == core::Role::Host)
                {
                    m_sync.mark_due(i);
                }
            });
        }
    }
}

void FieldMirror::routes(SyncRouter& router)
{
    router.on<core::FieldValuesMsg>([this](SyncContext& ctx, core::PlayerId, const core::FieldValuesMsg& m) {
        on_values(ctx.entities, m, ctx.now);
    });
}

void FieldMirror::start(SyncContext& ctx)
{
    stop();
    const core::Role role = ctx.role;
    const platform::Config& config = m_config;
    m_role = role;
    m_running = true;
    for (const FieldEntry& entry : field_entries())
    {
        m_active.push_back(entry_on(config, config.mirror_host_values, entry.gate));
        std::vector<std::string> names;
        for (const auto name : core::split_names(entry.fields))
        {
            names.emplace_back(name);
        }
        m_props.emplace_back(names.size());
        m_fields.push_back(std::move(names));
        if (m_active.back())
        {
            log_info(k_system, role == core::Role::Host ? std::format("sending {} to clients", entry.name)
                                                        : std::format("copying {} from the host", entry.name));
        }
    }
}

void FieldMirror::stop()
{
    m_running = false;
    m_active.clear();
    m_fields.clear();
    m_props.clear();
    m_sync.clear();
    m_singletons.clear();
    m_problems.clear();
    m_retry.reset();
    m_recheck.reset();
}

void FieldMirror::tick(SyncContext& ctx)
{
    EntityRegistry& entities = ctx.entities;
    const double now = ctx.now;
    if (!m_running)
    {
        return;
    }
    if (m_role == core::Role::Host)
    {
        for (std::uint16_t i = 0; i < m_active.size(); ++i)
        {
            if (m_active[i] && m_sync.due(i, now, field_entries()[i].period))
            {
                read_entry(ctx, entities, i, now);
            }
        }
        return;
    }
    if (m_sync.holding() && !m_retry.waiting(now))
    {
        m_retry.wait(now);
        for (const auto& msg : m_sync.take_held())
        {
            apply(entities, msg, now);
        }
    }
    // The host only sends a field when its own value changes, so a change this game makes by itself (a
    // customer copy's dirt, a pump closing) would otherwise stay until then.
    if (!m_recheck.waiting(now))
    {
        m_recheck.wait(now);
        for (const auto& msg : m_sync.host_values())
        {
            apply(entities, msg, now, true);
        }
    }
}

void FieldMirror::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (!m_running)
    {
        return;
    }
    for (const auto& msg : m_sync.snapshot())
    {
        ctx.out.to_player(id, msg);
    }
}

void FieldMirror::on_values(EntityRegistry& entities, const core::FieldValuesMsg& msg, double now)
{
    if (!m_running || m_role != core::Role::Client)
    {
        return;
    }
    if (msg.entry >= m_active.size())
    {
        problem(msg.entry, Unknown, "the host sent values for an entry this build doesn't have");
        return;
    }
    if (!m_active[msg.entry])
    {
        problem(msg.entry, Off, "the host copies it but it is switched off here; ignored");
        return;
    }
    apply(entities, msg, now);
}

void FieldMirror::read_entry(SyncContext& ctx, EntityRegistry& entities, std::uint16_t index, double now)
{
    const FieldEntry& entry = field_entries()[index];
    if (entry.target == Target::Singleton)
    {
        if (UObject* obj = m_singletons.find(entry.class_name, now))
        {
            send_changes(ctx, index, core::k_no_entity, obj);
        }
        return;
    }
    std::vector<std::pair<core::NetId, UObject*>> found;
    if (entry.target == Target::Workers)
    {
        found = m_workers.workers();
    }
    else
    {
        for (const core::NetId id : entities.ids_of_class(entry.class_name))
        {
            found.emplace_back(id, entities.actor(id));
        }
    }
    std::vector<core::NetId> live;
    for (const auto& [id, actor] : found)
    {
        if (actor && is_a(actor, entry.class_name))
        {
            live.push_back(id);
            send_changes(ctx, index, id, actor);
        }
    }
    m_sync.prune(index, live);
}

UObject* FieldMirror::find_object(const FieldEntry& entry, core::NetId entity, EntityRegistry& entities, double now)
{
    switch (entry.target)
    {
    case Target::Singleton:
        return m_singletons.find(entry.class_name, now);
    case Target::Workers:
        return m_workers.worker(entity);
    default:
        return entities.actor(entity);
    }
}

void FieldMirror::send_changes(SyncContext& ctx, std::uint16_t index, core::NetId entity, UObject* obj)
{
    const auto& names = m_fields[index];
    std::vector<std::optional<std::string>> texts;
    texts.reserve(names.size());
    for (std::size_t field = 0; field < names.size(); ++field)
    {
        texts.push_back(read_field(index, field, obj));
    }
    std::vector<std::uint8_t> too_long;
    auto values = m_sync.changed(index, entity, texts, &too_long);
    for (const auto field : too_long)
    {
        problem(index, TooLong,
                std::format("'{}' is longer than {} characters as text; not copied", names[field],
                            core::k_max_mirror_text));
    }
    if (!values.empty())
    {
        ctx.out.broadcast(core::FieldValuesMsg{index, entity, std::move(values)});
    }
}

FProperty* FieldMirror::property(std::uint16_t index, std::size_t field, UObject* obj)
{
    UObject* cls = obj->GetClassPrivate();
    auto& known = m_props[index][field];
    for (const KnownProperty& k : known)
    {
        if (k.cls.Get() == cls)
        {
            return k.prop;
        }
    }
    FProperty* prop = find_property(obj, m_fields[index][field]);
    if (prop && cls)
    {
        // A class that is gone no longer matches, so its entry can go when the next one is added.
        std::erase_if(known, [](const KnownProperty& k) { return !k.cls.Get(); });
        known.push_back({FWeakObjectPtr(cls), prop});
    }
    return prop;
}

std::optional<std::string> FieldMirror::read_field(std::uint16_t index, std::size_t field, UObject* obj)
{
    FProperty* prop = property(index, field, obj);
    if (!prop)
    {
        const std::string cls = narrow(obj->GetClassPrivate()->GetName());
        problem(index, NoProperty, std::format("{} has no property '{}'", cls, m_fields[index][field]));
        return std::nullopt;
    }
    return export_text(prop, prop->ContainerPtrToValuePtr<void>(obj), obj);
}

bool FieldMirror::apply(EntityRegistry& entities, const core::FieldValuesMsg& msg, double now, bool recheck)
{
    const FieldEntry& entry = field_entries()[msg.entry];
    UObject* obj = find_object(entry, msg.entity, entities, now);
    if (!obj)
    {
        if (!recheck)
        {
            problem(msg.entry, Waiting, "waiting for its object to exist here");
            m_sync.hold(msg);
        }
        return false;
    }
    if (!is_a(obj, entry.class_name))
    {
        problem(msg.entry, WrongClass,
                std::format("entity {} is not a {}; dropped", msg.entity, narrow(entry.class_name)));
        return true;
    }
    if (!recheck)
    {
        m_sync.applied(msg);
    }
    bool wrote = false;
    for (const auto& value : msg.values)
    {
        wrote = write_field(msg.entry, obj, value) || wrote;
    }
    if (wrote)
    {
        after_apply(msg.entry, obj, now);
        if (recheck)
        {
            problem(msg.entry, Reverted, "this game changed it itself; put the host's value back");
        }
        else
        {
            problem(msg.entry, Applied, "applied the host's values; later ones are logged only with ExtraLogging");
        }
    }
    return true;
}

bool FieldMirror::write_field(std::uint16_t index, UObject* obj, const core::TextValue& value)
{
    const auto& names = m_fields[index];
    if (value.index >= names.size())
    {
        problem(index, Unknown, std::format("the host sent field {} of {}", value.index, names.size()));
        return false;
    }
    FProperty* prop = property(index, value.index, obj);
    if (!prop)
    {
        problem(index, NoProperty, std::format("no property '{}' here", names[value.index]));
        return false;
    }
    void* addr = prop->ContainerPtrToValuePtr<void>(obj);
    const std::string text = core::bytes_text(value.text);
    if (export_text(prop, addr, obj) == text)
    {
        return false;
    }
    ReplayScope replay;
    if (!import_text(prop, addr, text, obj))
    {
        problem(index, BadText, std::format("'{}' didn't take the host's text: {}", names[value.index], text));
        return false;
    }
    trace(core::LogCat::Mirror, k_system, "{}.{} = {}", field_entries()[index].name, names[value.index], text);
    return true;
}

void FieldMirror::after_apply(std::uint16_t index, UObject* obj, double now)
{
    const wchar_t* path = field_entries()[index].after_apply;
    if (!path)
    {
        return;
    }
    auto* fn = find_object_as<UFunction>(path);
    if (!fn)
    {
        problem(index, NoAfterApply, std::format("no function '{}' here", narrow(path)));
        return;
    }
    const std::wstring cls = class_of_path(narrow(path));
    UObject* target = is_a(obj, cls) ? obj : m_singletons.find(cls, now);
    if (!target)
    {
        problem(index, NoAfterApply, std::format("no {} here to call '{}' on", narrow(cls), narrow(path)));
        return;
    }
    ParmsBlock parms(fn);
    ReplayScope replay;
    target->ProcessEvent(fn, parms.data());
}

void FieldMirror::problem(std::uint16_t index, Problem kind, const std::string& what)
{
    if (!m_problems.first(index, kind))
    {
        return;
    }
    const std::string name =
        index < field_entries().size() ? std::string(field_entries()[index].name) : std::format("entry {}", index);
    if (kind == Waiting || kind == Applied || kind == Reverted)
    {
        log_info(k_system, std::format("{}: {}", name, what));
    }
    else
    {
        log_warn(k_system, std::format("{}: {} (logged once)", name, what));
    }
}

} // namespace gsscoop::game
