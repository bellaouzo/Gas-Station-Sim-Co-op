#pragma once
// Tracer noise filter. No UE4SS in here so it can be unit-tested.
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace gsstracer
{

struct FilterSettings
{
    std::vector<std::string> include_prefixes{"/Game/", "/Script/GSS2."}; // empty = everything
    std::vector<std::string> exclude_substrings{"ExecuteUbergraph", "Tick"};
    std::vector<std::string> baseline_keep; // the baseline never mutes paths containing one of these
    int hot_calls_per_second{30};
    int per_frame_streak{4}; // 0 = off
};

// Items are trimmed and empty ones dropped.
std::vector<std::string> split_list(std::string_view text, char separator = ';');

bool contains_any(std::string_view path, const std::vector<std::string>& substrings);

class TraceFilter
{
  public:
    enum class Verdict
    {
        Log,
        Skip,
        BecameHot, // just muted, so the caller can log it once
    };

    explicit TraceFilter(FilterSettings settings) : m_settings(std::move(settings)) {}

    // Mutes and call counts are kept.
    void set_settings(FilterSettings settings) { m_settings = std::move(settings); }

    // path looks like "/Game/Blueprints/X.X_C:DoThing"
    bool matches(std::string_view path) const;
    bool baseline_keeps(std::string_view path) const { return contains_any(path, m_settings.baseline_keep); }

    // Only for functions that matched. key is any per-function id, we use the UFunction pointer.
    // kept functions are skipped while the baseline runs but never muted by it.
    Verdict on_call(std::uintptr_t key, double now, std::uint64_t frame, bool kept = false);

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
