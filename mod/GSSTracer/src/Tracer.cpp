#include "Tracer.h"

#include "BytecodeDump.h"
#include "ParamText.h"
#include "TracerLog.h"
#include "TraceText.h"

#include <algorithm>
#include <ctime>
#include <format>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/FFrame.hpp>
#include <Unreal/Hooks/Hooks.hpp>
#include <Unreal/UFunctionStructs.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsstracer
{
namespace
{

using namespace RC::Unreal;

thread_local int t_depth = 0; // tracked even while inactive so it stays balanced
Tracer* g_tracer = nullptr;   // hook callbacks can't capture, so one tracer per process

std::tm local_now()
{
    const std::time_t secs = std::time(nullptr);
    std::tm now{};
    localtime_s(&now, &secs);
    return now;
}

// Two traces started in the same second by one instance get -2, -3, ...
std::filesystem::path unused_path(const std::filesystem::path& dir, const std::string& name)
{
    std::error_code ec;
    auto path = dir / name;
    const auto stem = path.stem().string();
    for (int n = 2; std::filesystem::exists(path, ec); ++n)
    {
        path = dir / std::format("{}-{}.log", stem, n);
    }
    return path;
}

const Hook::FCallbackOptions k_options{false, false, STR("GSSTracer"), STR("Trace")};

} // namespace

Tracer::Tracer(std::filesystem::path trace_dir, std::filesystem::path config_path, TraceRun run)
    : m_trace_dir(std::move(trace_dir)), m_config_path(std::move(config_path)), m_run(std::move(run)),
      m_config(load_or_create_tracer_config(m_config_path)), m_filter(m_config.filter)
{
    g_tracer = this;
}

Tracer::~Tracer()
{
    stop_recording();
    remove_hooks();
    g_tracer = nullptr;
}

Tracer::FnInfo& Tracer::info(UFunction* function)
{
    auto [it, inserted] = m_functions.try_emplace(function);
    if (inserted)
    {
        it->second.path = narrow(function->GetPathName());
        classify(it->second);
    }
    return it->second;
}

void Tracer::classify(FnInfo& fn) const
{
    fn.matches = m_filter.matches(fn.path);
    fn.log_params = contains_any(fn.path, m_config.param_functions);
    fn.baseline_kept = fn.log_params || m_filter.baseline_keeps(fn.path);
}

void Tracer::reload_config()
{
    TracerConfig fresh = load_or_create_tracer_config(m_config_path);
    if (m_hooks_installed && needs_new_hooks(m_config, fresh))
    {
        remove_hooks();
        log_info("hook or filter settings changed; hooks will be installed again");
    }
    std::scoped_lock lock(m_mutex);
    m_config = std::move(fresh);
    m_filter.set_settings(m_config.filter);
    for (auto& [fn, inf] : m_functions)
    {
        classify(inf);
    }
}

void Tracer::dump_scripts()
{
    for (const auto& path : m_config.dump_script)
    {
        const auto out = m_trace_dir / script_file_name(path);
        if (dump_function_script(path, out))
        {
            log_info(std::format("bytecode of {} written to {}", path, out.string()));
        }
        else
        {
            log_error(std::format("DumpScript: no loaded function is called {}", path));
        }
    }
}

void Tracer::enter(Source source, UObject* context, UFunction* function, std::uint8_t* parms, FFrame* script_frame)
{
    const int depth = t_depth++;
    if (!active() || !function)
    {
        return;
    }
    std::scoped_lock lock(m_mutex);
    m_seen[source == Source::Event ? 0 : source == Source::Script ? 1 : 2]++;
    FnInfo& fn = info(function);
    if (!fn.matches || (source == Source::Event && fn.native_hooked))
    {
        return; // natives with their own hook already got reported there
    }
    switch (m_filter.on_call(reinterpret_cast<std::uintptr_t>(function), m_now, m_frame, fn.baseline_kept))
    {
    case TraceFilter::Verdict::Log:
        if (m_recording)
        {
            write_line(source, context, function, fn, parms, script_frame, depth);
        }
        break;
    case TraceFilter::Verdict::BecameHot:
        if (m_recording)
        {
            m_buffer += std::format("{:9.3f} -  (muted: runs every frame or >{} calls/s) {}\n", m_now - m_t0,
                                    m_config.filter.hot_calls_per_second, fn.path);
        }
        break;
    case TraceFilter::Verdict::Skip:
        break;
    }
}

void Tracer::leave()
{
    t_depth = std::max(0, t_depth - 1);
}

void Tracer::write_line(Source source, UObject* context, UFunction* function, FnInfo& fn, std::uint8_t* parms,
                        FFrame* script_frame, int depth)
{
    std::string who = "?";
    if (context)
    {
        auto* cls = context->GetClassPrivate();
        who = (cls ? narrow(cls->GetName()) : std::string("?")) + "/" + narrow(context->GetName());
    }
    const std::string args =
        fn.log_params ? param_text(function, parms, script_frame, m_config.max_value_chars) : std::string();
    const int indent = std::min(depth, 30) * 2;
    m_buffer += std::format("{:9.3f} {} {:{}}{}{}  <{}>\n", m_now - m_t0, static_cast<char>(source), "", indent,
                            fn.path, args, who);
    if (fn.logged++ == 0)
    {
        fn.first_logged = m_now - m_t0;
    }
    ++m_lines;
}

void Tracer::tick(double now)
{
    {
        std::scoped_lock lock(m_mutex);
        m_now = now;
        ++m_frame;
    }
    if (m_req_clear.exchange(false))
    {
        std::scoped_lock lock(m_mutex);
        m_filter.clear_mutes();
        log_info("mutes cleared");
    }
    if (m_req_baseline.exchange(false) && !m_baselining)
    {
        reload_config();
        install_hooks();
        std::scoped_lock lock(m_mutex);
        m_filter.set_baseline(true);
        m_baseline_end = now + m_config.baseline_seconds;
        m_baselining = true;
        log_info(std::format("baseline: stand still / do nothing for {:.0f} s ...", m_config.baseline_seconds));
    }
    if (m_baselining && now >= m_baseline_end)
    {
        std::scoped_lock lock(m_mutex);
        m_filter.set_baseline(false);
        m_baselining = false;
        log_info(
            std::format("baseline done: {} functions muted. Now press F2 and do the action.", m_filter.muted_count()));
    }
    if (m_req_toggle.exchange(false))
    {
        m_recording ? stop_recording() : start_recording(now);
    }
    flush();
}

void Tracer::start_recording(double now)
{
    if (!m_baselining)
    {
        reload_config();
    }
    std::error_code ec;
    std::filesystem::create_directories(m_trace_dir, ec);
    dump_scripts();
    install_hooks();
    const std::tm started = local_now();
    std::scoped_lock lock(m_mutex);
    m_out_path = unused_path(m_trace_dir, trace_file_name(m_run.role, m_run.pid, started));
    m_out.open(m_out_path);
    m_t0 = now;
    m_lines = 0;
    std::fill(std::begin(m_seen), std::end(m_seen), 0);
    for (auto& [fn, inf] : m_functions)
    {
        inf.logged = 0;
        inf.first_logged = -1.0;
    }
    m_buffer += trace_header(m_run, m_config, started, m_filter.muted_count());
    m_recording = true;
    log_info("recording into " + m_out_path.string() + "; press F2 again to stop");
}

void Tracer::stop_recording()
{
    if (!m_recording)
    {
        return;
    }
    m_recording = false;
    std::scoped_lock lock(m_mutex);
    std::vector<const FnInfo*> used;
    for (const auto& [fn, inf] : m_functions)
    {
        if (inf.logged > 0)
        {
            used.push_back(&inf);
        }
    }
    std::sort(used.begin(), used.end(), [](auto* a, auto* b) { return a->first_logged < b->first_logged; });
    m_buffer +=
        std::format("\n# summary: {} lines, {} unique functions (first seen, count, path)\n", m_lines, used.size());
    for (const auto* inf : used)
    {
        m_buffer += std::format("# {:9.3f} {:6} {}\n", inf->first_logged, inf->logged, inf->path);
    }
    m_buffer += std::format("# raw calls seen: E={} S={} N={}\n", m_seen[0], m_seen[1], m_seen[2]);
    if (m_out)
    {
        m_out << m_buffer;
        m_out.close();
    }
    m_buffer.clear();
    log_info(std::format("trace saved: {} ({} lines, {} functions; raw E={} S={} N={})", m_out_path.string(), m_lines,
                         used.size(), m_seen[0], m_seen[1], m_seen[2]));
}

void Tracer::flush()
{
    std::scoped_lock lock(m_mutex);
    if (m_out && !m_buffer.empty())
    {
        m_out << m_buffer;
        m_out.flush();
    }
    if (m_recording || !m_out)
    {
        m_buffer.clear();
    }
}

void Tracer::install_hooks()
{
    if (m_hooks_installed)
    {
        return;
    }
    m_hooks_installed = true;
    if (m_config.hook_script)
    {
        m_global_hook_ids.push_back(Hook::RegisterProcessLocalScriptFunctionPreCallback(
            [](auto&, UObject* ctx, FFrame& stack, void*) {
                g_tracer->enter(Source::Script, ctx, stack.Node(), stack.Locals(), &stack);
            },
            k_options));
        m_global_hook_ids.push_back(Hook::RegisterProcessLocalScriptFunctionPostCallback(
            [](auto&, UObject*, FFrame&, void*) { g_tracer->leave(); }, k_options));
    }
    if (m_config.hook_events)
    {
        m_global_hook_ids.push_back(Hook::RegisterProcessEventPreCallback(
            [](auto&, UObject* ctx, UFunction* fn, void* parms) {
                // Blueprint functions are reported by the script hook; only natives here.
                if (fn && fn->HasAnyFunctionFlags(FUNC_Native))
                {
                    g_tracer->enter(Source::Event, ctx, fn, static_cast<std::uint8_t*>(parms));
                }
                else
                {
                    g_tracer->enter(Source::Event, nullptr, nullptr); // keep depth balanced
                }
            },
            k_options));
        m_global_hook_ids.push_back(Hook::RegisterProcessEventPostCallback(
            [](auto&, UObject*, UFunction*, void*) { g_tracer->leave(); }, k_options));
    }
    if (m_config.hook_native)
    {
        install_native_hooks();
    }
    log_info(std::format("hooks installed: script={} events={} native={} ({} functions)", m_config.hook_script,
                         m_config.hook_events, m_config.hook_native, m_native_hooks.size()));
}

void Tracer::install_native_hooks()
{
    std::scoped_lock lock(m_mutex); // info() mutates m_functions
    std::vector<UFunction*> targets;
    UObjectGlobals::ForEachUObject([&](UObject* obj, int32, int32) {
        if (obj && obj->IsA<UFunction>())
        {
            auto* fn = static_cast<UFunction*>(obj);
            if (fn->HasAnyFunctionFlags(FUNC_Native))
            {
                FnInfo& inf = info(fn);
                if (inf.path.starts_with(m_config.native_prefix) && inf.matches)
                {
                    targets.push_back(fn);
                }
            }
        }
        return RC::LoopAction::Continue;
    });
    for (UFunction* fn : targets)
    {
        auto ids = UObjectGlobals::RegisterHook(
            fn,
            [](UnrealScriptFunctionCallableContext& ctx, void* data) {
                auto* fn = static_cast<UFunction*>(data);
                // If the stack is the caller's, the arguments may still be unread bytecode.
                std::uint8_t* parms = ctx.TheStack.Node() == fn ? ctx.TheStack.Locals() : nullptr;
                g_tracer->enter(Source::Native, ctx.Context, fn, parms);
            },
            [](UnrealScriptFunctionCallableContext&, void*) { g_tracer->leave(); }, fn);
        m_native_hooks.emplace_back(fn, ids);
        m_functions[fn].native_hooked = true;
    }
}

void Tracer::remove_hooks()
{
    for (auto& [fn, ids] : m_native_hooks)
    {
        UObjectGlobals::UnregisterHook(fn, ids);
    }
    {
        // not held around the unregister calls: a hook running on another thread waits for this lock
        std::scoped_lock lock(m_mutex);
        for (auto& [fn, ids] : m_native_hooks)
        {
            m_functions[fn].native_hooked = false;
        }
    }
    m_native_hooks.clear();
    for (const auto id : m_global_hook_ids)
    {
        Hook::UnregisterCallback(id);
    }
    m_global_hook_ids.clear();
    m_hooks_installed = false;
}

} // namespace gsstracer
