#include "HookRegistry.h"

#include "HookTiming.h"
#include "Log.h"
#include "ObjectLookup.h"

#include <algorithm>
#include <chrono>
#include <exception>
#include <format>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/FFrame.hpp>
#include <Unreal/Hooks/Hooks.hpp>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UFunction.hpp>
#include <Unreal/UFunctionStructs.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;
using namespace hook_timing;

const Hook::FCallbackOptions k_options{false, false, STR("GSSCoop"), STR("HookRegistry")};

// The script callbacks are captureless, so they reach the registry through this.
HookRegistry* g_registry = nullptr;

double g_now = 0.0; // the last tick's, for the callbacks
std::uint64_t g_frame = 0;

void run_callback(HookEntry& entry, const HookFn& fn, UObject* self, std::uint8_t* locals, bool post,
                  void* result = nullptr, FFrame* frame = nullptr, FFrame* caller_frame = nullptr)
{
    if (!fn)
    {
        return;
    }
    Timed timed(entry);
    try
    {
        HookCall call(entry, self, locals, post, result, frame, caller_frame ? caller_frame->Node() : nullptr,
                      caller_frame ? caller_frame->Object() : nullptr);
        fn(call);
    }
    catch (...)
    {
        if (const auto report = entry.faults.failed(g_now); report.log)
        {
            log_error("hooks", std::format("{}: callback for '{}' threw: {}", entry.system, entry.path,
                                           core::fault_text(core::current_error(), report)));
        }
    }
}

bool run_block(HookEntry& entry, UObject* self, std::uint8_t* locals, FFrame* frame)
{
    if (!entry.block)
    {
        return false;
    }
    Timed timed(entry);
    try
    {
        HookCall call(entry, self, locals, false, nullptr, frame);
        return entry.block(call);
    }
    catch (...)
    {
        if (const auto report = entry.faults.failed(g_now); report.log)
        {
            log_error("hooks", std::format("{}: block check for '{}' threw, so the call runs: {}", entry.system,
                                           entry.path, core::fault_text(core::current_error(), report)));
        }
        return false;
    }
}

// The maps are keyed by address, and a function loaded after an unload can get a freed one's address
// before validate() notices. The weak pointer's serial number tells them apart.
bool live(const HookEntry& entry, UFunction* fn)
{
    return entry.weak.Get() == fn;
}

struct Dispatch
{
    explicit Dispatch(int& depth) : m_depth(depth) { ++m_depth; }
    ~Dispatch() { --m_depth; }
    Dispatch(const Dispatch&) = delete;
    Dispatch& operator=(const Dispatch&) = delete;
    int& m_depth;
};

bool any_blocks(const std::vector<HookEntry*>& entries, UFunction* fn, UObject* self, std::uint8_t* locals,
                FFrame* frame = nullptr)
{
    for (HookEntry* entry : entries)
    {
        if (live(*entry, fn) && run_block(*entry, self, locals, frame))
        {
            return true;
        }
    }
    return false;
}

// From bytecode a native gets its caller's frame; through ProcessEvent, a frame of its own.
FFrame* bytecode_caller(HookEntry& entry, FFrame& stack)
{
    return stack.Node() == entry.function ? nullptr : &stack;
}

void native_pre(UnrealScriptFunctionCallableContext& ctx, void* data)
{
    auto& entry = *static_cast<HookEntry*>(data);
    run_callback(entry, entry.pre, ctx.Context, ctx.TheStack.Locals(), false, nullptr, nullptr,
                 bytecode_caller(entry, ctx.TheStack));
}

void native_post(UnrealScriptFunctionCallableContext& ctx, void* data)
{
    auto& entry = *static_cast<HookEntry*>(data);
    run_callback(entry, entry.post, ctx.Context, ctx.TheStack.Locals(), true, ctx.RESULT_DECL, nullptr,
                 bytecode_caller(entry, ctx.TheStack));
}

} // namespace

HookRegistry::HookRegistry()
{
    g_registry = this;
}

HookRegistry::~HookRegistry()
{
    g_frame_entries.clear();
    for (auto& entry : m_entries)
    {
        if (entry->native && entry->weak.Get())
        {
            UObjectGlobals::UnregisterHook(entry->function, entry->native_ids);
        }
    }
    for (const auto id : m_global_callback_ids)
    {
        Hook::UnregisterCallback(id);
    }
    m_script.clear();
    m_event.clear();
    m_overrides.clear();
    g_registry = nullptr;
}

std::uint64_t HookRegistry::frame()
{
    return g_frame;
}

void HookRegistry::tick(double now)
{
    ++g_frame;
    m_now = now;
    g_now = now;
    if (std::exchange(m_detach_pending, false))
    {
        detach_blueprint_now();
    }
    for (const core::HookId id : m_table.due(now))
    {
        resolve(id, now);
    }
    if (const std::size_t count = std::exchange(m_hooked_now, 0); count > 0)
    {
        log_info("hooks", std::format("hooked {} function(s), {} of {} active", count, active_count(), m_table.size()));
    }
    if (m_validate.due(now))
    {
        validate(now);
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

// A Blueprint override's SuperStruct is the function it overrides. The name and class check covers an
// override whose chain doesn't lead there.
UFunction* HookRegistry::overridden_native(UFunction* fn)
{
    if (const auto it = m_override_of.find(fn); it != m_override_of.end())
    {
        return it->second;
    }
    UFunction* found = nullptr;
    int depth = 0;
    for (UStruct* s = fn->GetSuperStruct(); s && !found && depth < 16; s = s->GetSuperStruct(), ++depth)
    {
        if (m_overrides.contains(static_cast<UFunction*>(s)))
        {
            found = static_cast<UFunction*>(s);
        }
    }
    auto* owner = static_cast<UStruct*>(fn->GetOuterPrivate());
    for (auto it = m_overrides.begin(); !found && owner && it != m_overrides.end(); ++it)
    {
        auto* native_owner = static_cast<UStruct*>(it->first->GetOuterPrivate());
        if (it->first != fn && native_owner && fn->GetFName().Equals(it->first->GetFName()) &&
            owner->IsChildOf(native_owner))
        {
            found = it->first;
        }
    }
    m_override_of.emplace(fn, found);
    return found;
}

void HookRegistry::ensure_script_callbacks()
{
    if (std::exchange(m_script_callbacks, true))
    {
        return;
    }
    // Skipping ProcessLocalScriptFunction skips the Blueprint body only. The caller still copies out
    // params and destroys the frame, so the engine stays consistent.
    m_global_callback_ids.push_back(Hook::RegisterProcessLocalScriptFunctionPreCallback(
        [](Hook::TCallbackIterationData<void>& info, UObject* self, FFrame& stack, void*) {
            if (g_registry && g_registry->script_pre(self, stack))
            {
                info.PreventOriginalFunctionCall();
            }
        },
        k_options));
    m_global_callback_ids.push_back(Hook::RegisterProcessLocalScriptFunctionPostCallback(
        [](Hook::TCallbackIterationData<void>& info, UObject* self, FFrame& stack, void* result) {
            if (g_registry)
            {
                g_registry->script_post(self, stack, info.OriginalFunctionCallPrevented(), result);
            }
        },
        k_options));
}

void HookRegistry::ensure_event_callbacks()
{
    if (std::exchange(m_event_callbacks, true))
    {
        return;
    }
    m_global_callback_ids.push_back(Hook::RegisterProcessEventPreCallback(
        [](Hook::TCallbackIterationData<void>& info, UObject* self, UFunction* fn, void* parms) {
            if (g_registry && g_registry->event_pre(self, fn, parms))
            {
                info.PreventOriginalFunctionCall();
            }
        },
        k_options));
}

// Safe to iterate the maps below: a callback can declare hooks, but only tick() changes the maps
// (detach_blueprint() waits for it while a callback runs). A stale entry is skipped here until
// validate() detaches it.

bool HookRegistry::script_pre(UObject* self, FFrame& stack)
{
    ++g_checked;
    UFunction* fn = stack.Node();
    if (!m_overrides.empty())
    {
        if (UFunction* native = overridden_native(fn))
        {
            Dispatch dispatch(m_dispatching);
            if (any_blocks(m_overrides[native], native, self, stack.Locals()))
            {
                return true;
            }
        }
    }
    if (m_script.empty())
    {
        return false;
    }
    auto it = m_script.find(fn);
    if (it == m_script.end())
    {
        return false;
    }
    Dispatch dispatch(m_dispatching);
    if (any_blocks(it->second, fn, self, stack.Locals(), &stack))
    {
        return true;
    }
    for (HookEntry* entry : it->second)
    {
        if (live(*entry, fn))
        {
            run_callback(*entry, entry->pre, self, stack.Locals(), false, nullptr, &stack);
        }
    }
    return false;
}

void HookRegistry::script_post(UObject* self, FFrame& stack, bool skipped, void* result)
{
    if (skipped || m_script.empty())
    {
        return;
    }
    UFunction* fn = stack.Node();
    if (auto it = m_script.find(fn); it != m_script.end())
    {
        Dispatch dispatch(m_dispatching);
        for (HookEntry* entry : it->second)
        {
            if (live(*entry, fn))
            {
                run_callback(*entry, entry->post, self, stack.Locals(), true, result, &stack);
            }
        }
    }
}

bool HookRegistry::event_pre(UObject* self, UFunction* function, void* parms)
{
    ++g_checked;
    if (m_event.empty())
    {
        return false;
    }
    auto it = m_event.find(function);
    if (it == m_event.end())
    {
        return false;
    }
    Dispatch dispatch(m_dispatching);
    return any_blocks(it->second, function, self, static_cast<std::uint8_t*>(parms));
}

} // namespace gsscoop::game
