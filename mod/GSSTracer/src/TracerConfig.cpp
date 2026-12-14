#include "TracerConfig.h"

#include "common/Ini.h"

#include <algorithm>

namespace gsstracer
{
namespace
{

constexpr const char* k_default_ini =
    R"(; GSSTracer configuration (research tool). Delete this file to regenerate defaults.
; It is read again at every F2 and F3, so changes apply without restarting the game.
; Keys (only when this game window has focus):
;   F2  start/stop recording into Mods\GSSTracer\traces\trace-<role>-<time>.log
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
; F3 never mutes functions whose path contains one of these. The hot filter still can.
Keep=TrySpawnVehicle;SpawnAICharacter;:StartAI;:InitializeTask;:StartTask;OnTimeUpdated_Hours;NextShiftStartsCheck;Event_Thief_C:CustomEvent;Event_NewEmployee_C:CustomEvent;RandomEmployees

[Params]
; Log argument values for functions whose path contains one of these. F3 never mutes them either.
Functions=Task Result;:AddMoney;:AddCashMoney;:AddFuelMoney;:FinishFuelMiniGame;:SetFuelSellPrice;:OpenCloseAllFuelStations;:UpdateHappyAngry;:UseItem;:OnHandleActorUpdated;:SetHandleActor;:RandomEmployees;:OnTimeUpdated_Hours;:UpdateTrashBinCapacity;:FinishBeginTask;:AutoFinishTask;:LeaveQueue;:LeaveFuelStation;:StartWaitingInLine;:AddReasonToStopTask
; Longest text logged for one argument. 0 = no limit.
MaxValueLength=120

[Debug]
; At every F2, write the bytecode of these Blueprint functions (full paths, ';'-separated) and the
; functions and properties it refers to into traces\script-<Class>-<Function>.txt.
; Example: /Game/Blueprints/AI/Humans/Task/GoToCash.GoToCash_C:StartTask
DumpScript=
)";

constexpr const char* k_default_keep = "TrySpawnVehicle;SpawnAICharacter;:StartAI;:InitializeTask;:StartTask;"
                                       "OnTimeUpdated_Hours;NextShiftStartsCheck;Event_Thief_C:CustomEvent;"
                                       "Event_NewEmployee_C:CustomEvent;RandomEmployees";
constexpr const char* k_default_params = "Task Result;:AddMoney;:AddCashMoney;:AddFuelMoney;:FinishFuelMiniGame;"
                                         ":SetFuelSellPrice;:OpenCloseAllFuelStations;:UpdateHappyAngry;:UseItem;"
                                         ":OnHandleActorUpdated;:SetHandleActor;:RandomEmployees;"
                                         ":OnTimeUpdated_Hours;:UpdateTrashBinCapacity;:FinishBeginTask;"
                                         ":AutoFinishTask;:LeaveQueue;:LeaveFuelStation;:StartWaitingInLine;"
                                         ":AddReasonToStopTask";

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
    c.filter.baseline_keep = split_list(ini_string(path, L"Baseline", L"Keep", k_default_keep));
    c.param_functions = split_list(ini_string(path, L"Params", L"Functions", k_default_params));
    c.max_value_chars = static_cast<std::size_t>(std::max(0, ini_int(path, L"Params", L"MaxValueLength", 120)));
    c.dump_script = split_list(ini_string(path, L"Debug", L"DumpScript", ""));
    return c;
}

bool needs_new_hooks(const TracerConfig& before, const TracerConfig& after)
{
    return before.hook_script != after.hook_script || before.hook_native != after.hook_native ||
           before.hook_events != after.hook_events || before.native_prefix != after.native_prefix ||
           before.filter.include_prefixes != after.filter.include_prefixes ||
           before.filter.exclude_substrings != after.filter.exclude_substrings;
}

} // namespace gsstracer
