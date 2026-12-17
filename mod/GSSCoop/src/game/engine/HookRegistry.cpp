#include "HookRegistry.h"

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
#include <Unreal/UFunctionStructs.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

const Hook::FCallbackOptions k_options{false, false, STR("GSSCoop"), STR("HookRegistry")};

// The script callbacks are captureless, so they reach the registry through this.
HookRegistry* g_registry = nullptr;

int g_own_work = 0;
double g_now = 0.0; // the last tick's, for the callbacks
std::uint64_t g_frame = 0;
int g_timed_depth = 0; // a callback can call a hooked function itself; only the outer one adds to the frame
double g_frame_seconds = 0.0;
std::uint64_t g_checked = 0;
std::vector<HookEntry*> g_frame_entries; // the entries with frame_seconds this frame
// Below this a frame's hooks aren't worth naming.
constexpr double k_name_top = 0.001;

// Times one callback into its hook's totals and, outside the mod's own work, into the frame's.
class Timed
{
  public:
    explicit Timed(HookEntry& entry) : m_entry(entry), m_start(std::chrono::steady_clock::now()) { ++g_timed_depth; }
    ~Timed()
    {
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - m_start).count();
        --g_timed_depth;
        ++m_entry.calls;
        m_entry.seconds += seconds;
        if (g_timed_depth == 0 && g_own_work == 0)
        {
            g_frame_seconds += seconds;
            if (m_entry.frame_seconds == 0.0)
            {
                g_frame_entries.push_back(&m_entry);
            }
            m_entry.frame_seconds += std::max(seconds, 1e-9); // nonzero, so it is listed once
        }
    }
    Timed(const Timed&) = delete;
    Timed& operator=(const Timed&) = delete;

  private:
    HookEntry& m_entry;
    std::chrono::steady_clock::time_point m_start;
};

std::string hook_name(const HookEntry& entry)
{
    const auto dot = entry.path.rfind('.');
    return entry.system + " " + (dot == std::string::npos ? entry.path : entry.path.substr(dot + 1));
}

void run_callback(HookEntry& entry, const HookFn& fn, UObject* self, std::uint8_t* locals, bool post,
                  void* result = nullptr, FFrame* frame = nullptr, FFrame* caller_frame = nullptr);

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

void* HookCall::out_ptr(std::string_view name, std::size_t size) const
{
    void* local = param_ptr(name, size);
    if (!local || !m_frame)
    {
        return local;
    }
    const std::wstring wide = widen(name);
    FProperty* prop = m_entry.function->FindProperty(FName(wide.c_str(), FNAME_Find));
    if (!prop || !prop->HasAnyPropertyFlags(CPF_OutParm))
    {
        return local;
    }
    // Null when the caller passed no variable for it: then nothing the caller reads can be set.
    return FindOutParamValueAddress(*m_frame, prop);
}

namespace
{

void run_callback(HookEntry& entry, const HookFn& fn, UObject* self, std::uint8_t* locals, bool post, void* result,
                  FFrame* frame, FFrame* caller_frame)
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

HookRegistry::OwnWork::OwnWork()
{
    ++g_own_work;
}

HookRegistry::OwnWork::~OwnWork()
{
    --g_own_work;
}

HookRegistry::FrameTime HookRegistry::take_frame()
{
    FrameTime out{g_frame_seconds, g_checked};
    const HookEntry* top = nullptr;
    for (HookEntry* entry : g_frame_entries)
    {
        if (!top || entry->frame_seconds > top->frame_seconds)
        {
            top = entry;
        }
    }
    if (top && out.seconds >= k_name_top)
    {
        out.top = hook_name(*top);
        out.top_seconds = top->frame_seconds;
    }
    for (HookEntry* entry : g_frame_entries)
    {
        entry->frame_seconds = 0.0;
    }
    g_frame_entries.clear();
    g_frame_seconds = 0.0;
    g_checked = 0;
    return out;
}

std::vector<core::HookTime> HookRegistry::take_window()
{
    std::vector<core::HookTime> out;
    for (auto& entry : m_entries)
    {
        if (entry->calls > 0)
        {
            out.push_back(core::HookTime{hook_name(*entry), entry->calls, entry->seconds});
        }
        entry->calls = 0;
        entry->seconds = 0.0;
    }
    return out;
}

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
