#pragma once
// Noise filter for the call tracer. Pure logic (no UE4SS), unit-tested in mod/tests.
//  - static: include path prefixes / exclude substrings, decided once per function
//  - baseline: while on, every function that fires gets muted (record "idle" noise, then act)
//  - hot: a function called more than N times within one second is muted automatically
//  - per-frame: a function that runs on K consecutive engine frames is muted (tick-like noise);
//    many calls within ONE frame (a burst, e.g. 18 markers spawning) do not count as a streak
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace gsstracer
{

struct FilterSettings
{
    std::vector<std::string> include_prefixes{"/Game/", "/Script/GSS2."};  // empty = everything
    std::vector<std::string> exclude_substrings{"ExecuteUbergraph", "Tick"};
    int hot_calls_per_second{30};
    int per_frame_streak{4};  // 0 = off
};

// "a; b ;c" -> {"a","b","c"} (trimmed, empties dropped)
std::vector<std::string> split_list(std::string_view text, char separator = ';');

class TraceFilter
{
  public:
    enum class Verdict
    {
        Log,
        Skip,
        BecameHot,  // muted just now; caller logs a one-line note
    };

    explicit TraceFilter(FilterSettings settings) : m_settings(std::move(settings)) {}

    // Static decision for a function path like "/Game/Blueprints/X.X_C:DoThing".
    bool matches(std::string_view path) const;

    // Per call, for functions that matched. key identifies the function (e.g. its pointer);
    // frame is the engine frame counter.
    Verdict on_call(std::uintptr_t key, double now, std::uint64_t frame);

    void set_baseline(bool on) { m_baseline = on; }
    bool baseline() const { return m_baseline; }
    void clear_mutes();
    std::size_t muted_count() const;

  private:
    struct Stats
    {
        double window_start{-1.0};
        int count{};
        std::uint64_t last_frame{};
        int streak{};
        bool muted{};
    };

    FilterSettings m_settings;
    std::unordered_map<std::uintptr_t, Stats> m_stats;
    bool m_baseline{};
};

} // namespace gsstracer
