#include "HookRegistry.h"

#include "Log.h"

#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/FFrame.hpp>
#include <Unreal/Hooks/Hooks.hpp>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UFunction.hpp>
#include <Unreal/UFunctionStructs.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

#include <algorithm>
#include <exception>
#include <format>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr double k_validate_interval = 1.0;
const Hook::FCallbackOptions k_options{false, false, STR("GSSCoop"), STR("HookRegistry")};

// The script callbacks are captureless, so they reach the registry through this.
HookRegistry* g_registry = nullptr;

void run_callback(HookEntry& entry, const HookFn& fn, UObject* self, std::uint8_t* locals, bool post);

} // namespace

UFunction* HookCall::function() const
{
    return m_entry.function;
}

const std::string& HookCall::path() const
{
    return m_entry.path;
}

void* HookCall::param_ptr(std::string_view name, std::size_t size) const
{
    if (!m_locals || !m_entry.function)
    {
        return nullptr;
    }
    auto it = m_entry.params.find(name);
    if (it == m_entry.params.end())
    {
        HookEntry::ParamSlot slot;
        const std::wstring wide = widen(name);
        FProperty* prop = m_entry.function->FindProperty(FName(wide.c_str(), FNAME_Find));
        if (!prop || !prop->HasAnyPropertyFlags(CPF_Parm))
        {
            log_error("hooks", std::format("{}: '{}' has no parameter '{}'", m_entry.system, m_entry.path, name));
        }
        else if (static_cast<std::size_t>(prop->GetSize()) != size)
        {
            log_error("hooks", std::format("{}: '{}' parameter '{}' is {} bytes, read as {}", m_entry.system,
                                           m_entry.path, name, prop->GetSize(), size));
        }
        else
        {
            slot.offset = prop->GetOffset_Internal();
            slot.size = prop->GetSize();
        }
        it = m_entry.params.emplace(std::string(name), slot).first;
    }
    return it->second.offset < 0 ? nullptr : m_locals + it->second.offset;
}

namespace
{

void run_callback(HookEntry& entry, const HookFn& fn, UObject* self, std::uint8_t* locals, bool post)
{
    if (!fn)
    {
        return;
    }
    try
    {
        HookCall call(entry, self, locals, post);
        fn(call);
    }
    catch (const std::exception& e)
    {
        if (!std::exchange(entry.threw_logged, true))
        {
            log_error("hooks", std::format("{}: callback for '{}' threw: {}", entry.system, entry.path, e.what()));
        }
    }
    catch (...)
    {
        if (!std::exchange(entry.threw_logged, true))
        {
            log_error("hooks", std::format("{}: callback for '{}' threw", entry.system, entry.path));
        }
    }
}

void native_pre(UnrealScriptFunctionCallableContext& ctx, void* data)
{
    auto& entry = *static_cast<HookEntry*>(data);
    run_callback(entry, entry.pre, ctx.Context, ctx.TheStack.Locals(), false);
}

void native_post(UnrealScriptFunctionCallableContext& ctx, void* data)
{
    auto& entry = *static_cast<HookEntry*>(data);
    run_callback(entry, entry.post, ctx.Context, ctx.TheStack.Locals(), true);
}

} // namespace

HookRegistry::HookRegistry()
{
    g_registry = this;
}

HookRegistry::~HookRegistry()
{
    for (auto& entry : m_entries)
    {
        if (entry->native && entry->weak.Get())
        {
            UObjectGlobals::UnregisterHook(entry->function, entry->native_ids);
        }
    }
    for (const auto id : m_script_callback_ids)
    {
        Hook::UnregisterCallback(id);
    }
    m_script.clear();
    g_registry = nullptr;
}

std::optional<core::HookId> HookRegistry::on(std::string_view path, std::string_view system, HookFn pre, HookFn post)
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
    m_entries.push_back(std::move(entry));
    return id;
}

void HookRegistry::tick(double now)
{
    for (const core::HookId id : m_table.due(now))
    {
        resolve(id, now);
    }
    if (now >= m_next_validate)
    {
        m_next_validate = now + k_validate_interval;
        validate(now);
    }
}

void HookRegistry::resolve(core::HookId id, double now)
{
    HookEntry& entry = *m_entries[id];
    auto* fn = UObjectGlobals::StaticFindObject<UFunction*>(nullptr, nullptr, widen(entry.path));
    if (!fn)
    {
        if (m_table.missing(id, now))
        {
            log_warn("hooks", std::format("{}: '{}' not found yet; retrying every 2 s (Blueprint functions appear "
                                          "once their map loads)",
                                          entry.system, entry.path));
        }
        return;
    }
    entry.function = fn;
    entry.weak = FWeakObjectPtr(fn);
    entry.params.clear();
    entry.native = fn->HasAnyFunctionFlags(FUNC_Native);
    const bool ok = entry.native ? attach_native(entry) : attach_script(entry);
    if (ok)
    {
        m_table.resolved(id);
        log_info("hooks", std::format("{}: hooked '{}' ({})", entry.system, entry.path,
                                      entry.native ? "native" : "Blueprint"));
    }
    else
    {
        entry.function = nullptr;
        m_table.unsupported(id);
    }
}

bool HookRegistry::attach_native(HookEntry& entry)
{
    try
    {
        entry.native_ids = UObjectGlobals::RegisterHook(entry.function, native_pre, native_post, &entry);
        return true;
    }
    catch (const std::exception& e)
    {
        log_error("hooks", std::format("{}: UE4SS can't hook '{}': {}", entry.system, entry.path, e.what()));
        return false;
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

void HookRegistry::detach(HookEntry& entry)
{
    if (!entry.native)
    {
        if (auto it = m_script.find(entry.function); it != m_script.end())
        {
            std::erase(it->second, &entry);
            if (it->second.empty())
            {
                m_script.erase(it);
            }
        }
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

void HookRegistry::ensure_script_callbacks()
{
    if (!m_script_callback_ids.empty())
    {
        return;
    }
    m_script_callback_ids.push_back(Hook::RegisterProcessLocalScriptFunctionPreCallback(
        [](auto&, UObject* self, FFrame& stack, void*) {
            if (g_registry)
            {
                g_registry->on_script_call(self, stack, false);
            }
        },
        k_options));
    m_script_callback_ids.push_back(Hook::RegisterProcessLocalScriptFunctionPostCallback(
        [](auto&, UObject* self, FFrame& stack, void*) {
            if (g_registry)
            {
                g_registry->on_script_call(self, stack, true);
            }
        },
        k_options));
}

void HookRegistry::on_script_call(UObject* self, FFrame& stack, bool post)
{
    if (m_script.empty())
    {
        return;
    }
    auto it = m_script.find(stack.Node());
    if (it == m_script.end())
    {
        return;
    }
    // Safe to iterate: a callback can declare hooks, but only tick() touches m_script.
    for (HookEntry* entry : it->second)
    {
        run_callback(*entry, post ? entry->post : entry->pre, self, stack.Locals(), post);
    }
}

} // namespace gsscoop::game
