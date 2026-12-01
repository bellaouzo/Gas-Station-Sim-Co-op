#pragma once
// UE4SS-facing call tracer. Hooks three sources, filters through TraceFilter, and writes an
// indented call tree to Mods/GSSTracer/traces/trace-<time>.log:
//   S = Blueprint function bodies   (ProcessLocalScriptFunction; ProcessInternal funnels into it)
//   N = native game functions       (per-UFunction hooks on everything under NativePrefix)
//   E = other native functions called through ProcessEvent
// Hooks are installed lazily on first use. request_* are safe from any thread; everything else
// runs on the game thread (EngineTick / hook callbacks).
#include "TraceFilter.h"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UFunction;
} // namespace RC::Unreal

namespace gsstracer
{

struct TracerConfig
{
    FilterSettings filter;
    bool hook_script{true};
    bool hook_native{true};
    bool hook_events{true};
    std::string native_prefix{"/Script/GSS2."};
    double baseline_seconds{5.0};
};

class Tracer
{
  public:
    enum class Source : char
    {
        Event = 'E',
        Script = 'S',
        Native = 'N',
    };

    Tracer(std::filesystem::path trace_dir, TracerConfig config);
    ~Tracer();

    void request_toggle() { m_req_toggle = true; }
    void request_baseline() { m_req_baseline = true; }
    void request_clear() { m_req_clear = true; }

    void tick(double now);

    // Hook entry points.
    void enter(Source source, RC::Unreal::UObject* context, RC::Unreal::UFunction* function);
    void leave();
    bool active() const { return m_recording || m_baselining; }

  private:
    struct FnInfo
    {
        std::string path;
        bool matches{};
        bool native_hooked{};
        std::uint32_t logged{};
        double first_logged{-1.0};
    };

    FnInfo& info(RC::Unreal::UFunction* function);
    void install_hooks();
    void install_native_hooks();
    void remove_hooks();
    void start_recording(double now);
    void stop_recording();
    void write_line(Source source, RC::Unreal::UObject* context, FnInfo& fn, double now, int depth);
    void flush();

    std::filesystem::path m_trace_dir;
    TracerConfig m_config;
    TraceFilter m_filter;

    std::mutex m_mutex;  // guards everything below that hook callbacks touch
    std::unordered_map<RC::Unreal::UFunction*, FnInfo> m_functions;
    std::string m_buffer;
    std::ofstream m_out;
    std::filesystem::path m_out_path;
    double m_t0{};
    double m_now{};
    std::uint64_t m_frame{};  // engine frames, for TraceFilter's per-frame detection
    std::uint64_t m_seen[3]{};  // raw calls per source while active: E, S, N
    std::uint64_t m_lines{};

    std::atomic<bool> m_recording{false};
    std::atomic<bool> m_baselining{false};
    double m_baseline_end{};
    std::atomic<bool> m_req_toggle{false};
    std::atomic<bool> m_req_baseline{false};
    std::atomic<bool> m_req_clear{false};

    bool m_hooks_installed{};
    std::vector<std::uint64_t> m_global_hook_ids;
    std::vector<std::pair<RC::Unreal::UFunction*, std::pair<int, int>>> m_native_hooks;
};

} // namespace gsstracer
