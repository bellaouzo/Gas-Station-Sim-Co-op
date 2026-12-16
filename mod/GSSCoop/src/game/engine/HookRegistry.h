#pragma once
// Game thread only: declaring, tick() and every callback.
#include "core/Every.h"
#include "core/Faults.h"
#include "core/HookTable.h"
#include "core/PerfWindow.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <Unreal/FWeakObjectPtr.hpp>
#include <utility>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UFunction;
struct FFrame;
} // namespace RC::Unreal

namespace gsscoop::game
{

struct HookEntry;

class HookCall
{
  public:
    HookCall(HookEntry& entry, RC::Unreal::UObject* self, std::uint8_t* locals, bool post, void* result = nullptr,
             RC::Unreal::FFrame* frame = nullptr, RC::Unreal::UFunction* caller = nullptr,
             RC::Unreal::UObject* caller_self = nullptr)
        : m_entry(entry), m_self(self), m_locals(locals), m_post(post), m_result(result), m_frame(frame),
          m_caller(caller), m_caller_self(caller_self)
    {
    }

    RC::Unreal::UObject* self() const { return m_self; }
    RC::Unreal::UFunction* function() const;
    bool is_post() const { return m_post; }
    const std::string& path() const;
    // The raw parameter block, laid out as the function's properties. Blueprint functions also give their
    // frame, where by-ref arguments live (FindOutParamValueAddress); natives give none.
    std::uint8_t* locals() const { return m_locals; }
    RC::Unreal::FFrame* frame() const { return m_frame; }
    // Native hooks only: the Blueprint function whose bytecode called the native, or null when the call
    // came through ProcessEvent. A bytecode call's parameters are not in locals().
    RC::Unreal::UFunction* caller() const { return m_caller; }
    // The object that function was running on; null with caller().
    RC::Unreal::UObject* caller_self() const { return m_caller_self; }

    // Post hooks only: what the function returned.
    template <class T> std::optional<T> result() const
    {
        if (!m_result || !m_post)
        {
            return std::nullopt;
        }
        T value;
        std::memcpy(&value, m_result, sizeof(T));
        return value;
    }

    // Points into the engine's parameter block, so it is only valid during the callback.
    template <class T> T* param(std::string_view name) const { return static_cast<T*>(param_ptr(name, sizeof(T))); }
    template <class T> std::optional<T> get(std::string_view name) const
    {
        const T* p = param<T>(name);
        return p ? std::optional<T>(*p) : std::nullopt;
    }

    // Post hooks only: replaces what the function returns to its caller. False elsewhere. A Blueprint
    // function's own ReturnValue is set too, since its caller may copy that out after the hook.
    template <class T> bool set_return(T value)
    {
        if (!m_result || !m_post)
        {
            return false;
        }
        *static_cast<T*>(m_result) = value;
        if (m_frame)
        {
            if (void* own = param_ptr("ReturnValue", sizeof(T)))
            {
                *static_cast<T*>(own) = value;
            }
        }
        return true;
    }

    // Writes an out parameter where the caller reads it: for a Blueprint call that is the caller's own
    // variable (through the frame), not the parameter block. Works in a block, so a skipped function can
    // still hand back a result. False when nothing the caller reads was written.
    template <class T> bool set_out(std::string_view name, T value)
    {
        void* local = param_ptr(name, sizeof(T));
        void* out = out_ptr(name, sizeof(T));
        if (local)
        {
            *static_cast<T*>(local) = value;
        }
        if (out && out != local)
        {
            *static_cast<T*>(out) = value;
        }
        return out != nullptr;
    }

  private:
    void* param_ptr(std::string_view name, std::size_t size) const;
    void* out_ptr(std::string_view name, std::size_t size) const;

    HookEntry& m_entry;
    RC::Unreal::UObject* m_self;
    std::uint8_t* m_locals;
    bool m_post;
    void* m_result;
    RC::Unreal::FFrame* m_frame;
    RC::Unreal::UFunction* m_caller;
    RC::Unreal::UObject* m_caller_self;
};

using HookFn = std::function<void(HookCall&)>;
// Return true to skip the original function. Its out params and return value are left as the caller
// initialised them unless the check sets them (HookCall::set_out), and pre/post observers don't run for a
// skipped call.
using BlockFn = std::function<bool(HookCall&)>;

struct HookEntry
{
    struct ParamSlot
    {
        int offset{-1};
        int size{};
    };

    core::HookId id{};
    std::string path;
    std::string system;
    HookFn pre;
    HookFn post;
    BlockFn block;
    RC::Unreal::UFunction* function{};
    RC::Unreal::FWeakObjectPtr weak;
    bool native{};
    bool overrides{}; // the block also covers the native's Blueprint overrides
    bool reported_missing{};
    std::pair<int, int> native_ids{};
    std::map<std::string, ParamSlot, std::less<>> params;
    core::FaultCounter faults;
    std::uint64_t calls{}; // since the last take_window()
    double seconds{};
    double frame_seconds{}; // outer calls outside the mod's own work, since the last take_frame()
};

class HookRegistry
{
  public:
    HookRegistry();
    ~HookRegistry();
    HookRegistry(const HookRegistry&) = delete;
    HookRegistry& operator=(const HookRegistry&) = delete;

    std::optional<core::HookId> on(std::string_view path, std::string_view system, HookFn pre, HookFn post);
    std::optional<core::HookId> pre(std::string_view path, std::string_view system, HookFn fn)
    {
        return on(path, system, std::move(fn), {});
    }
    std::optional<core::HookId> post(std::string_view path, std::string_view system, HookFn fn)
    {
        return on(path, system, {}, std::move(fn));
    }
    // Natives can only be blocked when they are called through ProcessEvent (C++, timers, delegates).
    // A native called straight from Blueprint bytecode can't be skipped: block its Blueprint caller.
    std::optional<core::HookId> block(std::string_view path, std::string_view system, BlockFn fn);
    // block() on a native, with the same check for every Blueprint override of it. The engine runs the
    // override instead of the native, through ProcessEvent or straight from bytecode, so these always
    // block. An override's parameters are read with the native's layout.
    std::optional<core::HookId> block_overrides(std::string_view path, std::string_view system, BlockFn fn);

    void tick(double now);
    // Counts tick() calls, once a frame outside any game call; for core::CallDepth.
    static std::uint64_t frame();
    // Drops every Blueprint hook, so each is looked up again on the next tick. Call before a map load:
    // the functions about to be unloaded can have their addresses reused by the new map's.
    void detach_blueprint();

    std::size_t active_count() const { return m_table.count(core::HookState::Active); }

    // Callbacks that run while one of these is alive are the mod's own work, already timed by its
    // caller, so they are left out of the frame's hook time.
    struct OwnWork
    {
        OwnWork();
        ~OwnWork();
        OwnWork(const OwnWork&) = delete;
        OwnWork& operator=(const OwnWork&) = delete;
    };
    struct FrameTime
    {
        double seconds{};
        std::uint64_t checked{}; // game calls the hooks looked at
        std::string top;         // the hook that took the most, named only when the frame's hooks were slow
        double top_seconds{};
    };
    // Since the last call.
    FrameTime take_frame();
    // What each hook that ran took since the last call.
    std::vector<core::HookTime> take_window();
    const core::HookTable& table() const { return m_table; }

    bool script_pre(RC::Unreal::UObject* self, RC::Unreal::FFrame& stack);
    void script_post(RC::Unreal::UObject* self, RC::Unreal::FFrame& stack, bool skipped, void* result);
    bool event_pre(RC::Unreal::UObject* self, RC::Unreal::UFunction* function, void* parms);

  private:
    std::optional<core::HookId> add(std::string_view path, std::string_view system, HookFn pre, HookFn post,
                                    BlockFn block, bool overrides = false);
    void resolve(core::HookId id, double now);
    bool attach_native(HookEntry& entry);
    bool attach_script(HookEntry& entry);
    void attach_event(HookEntry& entry);
    bool attach_overrides(HookEntry& entry);
    RC::Unreal::UFunction* overridden_native(RC::Unreal::UFunction* fn);
    void detach(HookEntry& entry);
    void validate(double now);
    void detach_blueprint_now();
    void ensure_script_callbacks();
    void ensure_event_callbacks();

    using FunctionMap = std::unordered_map<RC::Unreal::UFunction*, std::vector<HookEntry*>>;

    core::HookTable m_table;
    std::vector<std::unique_ptr<HookEntry>> m_entries; // UE4SS keeps raw HookEntry pointers
    FunctionMap m_script;
    FunctionMap m_event;
    FunctionMap m_overrides; // keyed by the native
    // Blueprint function to the hooked native it overrides, or null; cleared with the Blueprint hooks
    std::unordered_map<RC::Unreal::UFunction*, RC::Unreal::UFunction*> m_override_of;
    std::vector<std::uint64_t> m_global_callback_ids;
    bool m_script_callbacks{};
    bool m_event_callbacks{};
    core::Every m_validate{1.0};
    double m_now{};
    int m_dispatching{}; // callbacks running; the maps must not change under them
    bool m_detach_pending{};
    std::size_t m_hooked_now{}; // resolved during this tick
};

} // namespace gsscoop::game
