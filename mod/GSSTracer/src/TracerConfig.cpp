#include "TracerConfig.h"

#include "common/Ini.h"

#include <algorithm>

namespace gsstracer
{
namespace
{

constexpr const char* k_default_ini = R"(; GSSTracer configuration (research tool). Delete this file to regenerate defaults.
; Keys (only when this game window has focus):
;   F2  start/stop recording -> Mods\GSSTracer\traces\trace-<time>.log
;   F3  baseline: mute everything that fires during the next few seconds (stand still first)
;   F4  clear all mutes

[Filter]
; Only functions whose path starts with one of these (';'-separated). Empty = everything (very noisy).
Include=/Game/;/Script/GSS2.
; Skip functions whose path contains any of these.
Exclude=ExecuteUbergraph;Tick
; Functions called more often than this per second are muted automatically.
HotCallsPerSecond=30
; Functions that run on this many consecutive frames (tick-like) are muted. 0 = off.
PerFrameStreak=4

[Hooks]
; Blueprint function bodies.
Script=1
; Native game functions: hooks every native UFunction under NativePrefix on first use.
Native=1
NativePrefix=/Script/GSS2.
; Other native functions called through ProcessEvent.
Events=1

[Baseline]
Seconds=5
)";

} // namespace

TracerConfig load_or_create_tracer_config(const std::filesystem::path& path)
{
    using gsscoop::platform::ini_int;
    using gsscoop::platform::ini_string;
    gsscoop::platform::ensure_ini(path, k_default_ini);

    TracerConfig c;
    c.filter.include_prefixes = split_list(ini_string(path, L"Filter", L"Include", "/Game/;/Script/GSS2."));
    c.filter.exclude_substrings = split_list(ini_string(path, L"Filter", L"Exclude", "ExecuteUbergraph;Tick"));
    c.filter.hot_calls_per_second = std::max(1, ini_int(path, L"Filter", L"HotCallsPerSecond", 30));
    c.filter.per_frame_streak = std::max(0, ini_int(path, L"Filter", L"PerFrameStreak", 4));
    c.hook_script = ini_int(path, L"Hooks", L"Script", 1) != 0;
    c.hook_native = ini_int(path, L"Hooks", L"Native", 1) != 0;
    c.hook_events = ini_int(path, L"Hooks", L"Events", 1) != 0;
    c.native_prefix = ini_string(path, L"Hooks", L"NativePrefix", c.native_prefix);
    c.baseline_seconds = std::max(1, ini_int(path, L"Baseline", L"Seconds", 5));
    return c;
}

} // namespace gsstracer
