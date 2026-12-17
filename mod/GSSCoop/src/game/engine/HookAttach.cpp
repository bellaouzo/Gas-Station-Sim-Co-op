// HookRegistry: declaring hooks, finding their functions, and attaching and detaching them.
#include "HookRegistry.h"
#include "Log.h"
#include "ObjectLookup.h"

#include <algorithm>
#include <format>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UFunction.hpp>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{

using namespace RC::Unreal;

std::optional<core::HookId> HookRegistry::on(std::string_view path, std::string_view system, HookFn pre, HookFn post)
{
    return add(path, system, std::move(pre), std::move(post), {});
}

std::optional<core::HookId> HookRegistry::block(std::string_view path, std::string_view system, BlockFn fn)
{
    return add(path, system, {}, {}, std::move(fn));
}

std::optional<core::HookId> HookRegistry::block_overrides(std::string_view path, std::string_view system, BlockFn fn)
{
    return add(path, system, {}, {}, std::move(fn), true);
}

std::optional<core::HookId> HookRegistry::add(std::string_view path, std::string_view system, HookFn pre, HookFn post,
                                              BlockFn block, bool overrides)
{
    if (!core::parse_hook_path(path))
    {
        log_error("hooks", std::format("{}: '{}' is not a UFunction path (\"/Package.Class:Function\")", system, path));
        return std::nullopt;
    }
    const core::HookId id = m_table.add(std::string(path), std::string(system));
    auto entry = std::make_unique<HookEntry>();
    entry->id = id;
    entry->path = path;
    entry->system = system;
    entry->pre = std::move(pre);
    entry->post = std::move(post);
    entry->block = std::move(block);
    entry->overrides = overrides;
    m_entries.push_back(std::move(entry));
    return id;
}

void HookRegistry::resolve(core::HookId id, double now)
{
    HookEntry& entry = *m_entries[id];
    auto* fn = find_object_as<UFunction>(widen(entry.path));
    if (!fn)
    {
        if (m_table.missing(id, now))
        {
            entry.reported_missing = true;
            // Native classes are always loaded, so only a missing native function is a problem.
            log(entry.path.starts_with("/Script/") ? LogLevel::Warning : LogLevel::Info, "hooks",
                std::format("{}: '{}' not found yet; retrying every 2 s (Blueprint functions appear once their map "
                            "loads)",
                            entry.system, entry.path));
        }
        return;
    }
    entry.function = fn;
    entry.weak = FWeakObjectPtr(fn);
    entry.params.clear();
    entry.native = fn->HasAnyFunctionFlags(FUNC_Native);
    bool ok = true;
    if (!entry.native)
    {
        ok = attach_script(entry);
    }
    else
    {
        if (entry.pre || entry.post)
        {
            ok = attach_native(entry);
        }
        if (ok && entry.block)
        {
            attach_event(entry);
        }
        if (ok && entry.block && entry.overrides && !attach_overrides(entry))
        {
            entry.overrides = false;
        }
    }
    if (ok)
    {
        m_table.resolved(id);
        const char* kind = !entry.native     ? "Blueprint"
                           : entry.overrides ? "native, blockable through ProcessEvent and in Blueprint overrides"
                           : entry.block     ? "native, blockable only through ProcessEvent"
                                             : "native";
        ++m_hooked_now;
        // A hook that was reported missing gets its own line, so the log shows it turned up. The rest are
        // counted in one line a tick.
        const bool was_missing = std::exchange(entry.reported_missing, false);
        if (was_missing || log_on(core::LogCat::General))
        {
            log(was_missing ? LogLevel::Info : LogLevel::Verbose, "hooks",
                std::format("{}: hooked '{}' ({})", entry.system, entry.path, kind));
        }
    }
    else
    {
        entry.function = nullptr;
        m_table.unsupported(id);
    }
}

bool HookRegistry::attach_script(HookEntry& entry)
{
    // A non-native function under /Script is a Blueprint event declared in C++. Only the Blueprint's
    // override ever executes, so a hook on the declaration would silently never fire.
    if (entry.path.starts_with("/Script/"))
    {
        log_error("hooks", std::format("{}: '{}' is a Blueprint event declared in C++; hook the Blueprint's "
                                       "override (/Game/...) instead",
                                       entry.system, entry.path));
        return false;
    }
    if (!UObject::ProcessLocalScriptFunctionInternal.is_ready())
    {
        log_error("hooks", std::format("{}: can't hook Blueprint function '{}': ProcessLocalScriptFunction "
                                       "was not found by UE4SS",
                                       entry.system, entry.path));
        return false;
    }
    ensure_script_callbacks();
    m_script[entry.function].push_back(&entry);
    return true;
}

void HookRegistry::attach_event(HookEntry& entry)
{
    ensure_event_callbacks();
    m_event[entry.function].push_back(&entry);
}

bool HookRegistry::attach_overrides(HookEntry& entry)
{
    if (!UObject::ProcessLocalScriptFunctionInternal.is_ready())
    {
        log_error("hooks", std::format("{}: can't block Blueprint overrides of '{}': ProcessLocalScriptFunction "
                                       "was not found by UE4SS",
                                       entry.system, entry.path));
        return false;
    }
    ensure_script_callbacks();
    m_overrides[entry.function].push_back(&entry);
    m_override_of.clear();
    return true;
}

void HookRegistry::detach(HookEntry& entry)
{
    auto& map = entry.native ? m_event : m_script;
    if (auto it = map.find(entry.function); it != map.end())
    {
        std::erase(it->second, &entry);
        if (it->second.empty())
        {
            map.erase(it);
        }
    }
    if (auto it = m_overrides.find(entry.function); it != m_overrides.end())
    {
        std::erase(it->second, &entry);
        if (it->second.empty())
        {
            m_overrides.erase(it);
        }
        m_override_of.clear();
    }
    // UE4SS stores native hooks on the UFunction itself, so a dead native has nothing left to unregister.
    entry.function = nullptr;
    entry.params.clear();
}

void HookRegistry::validate(double now)
{
    for (auto& entry : m_entries)
    {
        if (m_table.state(entry->id) == core::HookState::Active && !entry->weak.Get())
        {
            detach(*entry);
            m_table.lost(entry->id, now);
            log_info("hooks", std::format("{}: '{}' was unloaded; waiting for it again", entry->system, entry->path));
        }
    }
}

void HookRegistry::detach_blueprint()
{
    if (m_dispatching > 0)
    {
        m_detach_pending = true; // a callback is iterating the maps; tick() does it
        return;
    }
    detach_blueprint_now();
}

void HookRegistry::detach_blueprint_now()
{
    m_override_of.clear();
    std::size_t count = 0;
    for (auto& entry : m_entries)
    {
        if (!entry->native && m_table.state(entry->id) == core::HookState::Active)
        {
            detach(*entry);
            m_table.lost(entry->id, m_now);
            ++count;
        }
    }
    if (count > 0)
    {
        log_info("hooks", std::format("map change: {} Blueprint hook(s) will be looked up again", count));
    }
}

} // namespace gsscoop::game
