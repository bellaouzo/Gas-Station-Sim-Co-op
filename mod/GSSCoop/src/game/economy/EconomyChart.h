#pragma once
// The PC economy charts: UEconomyTrackingSubsystem keeps them in a TMap<FString, FEconomyDayInfo> at 0x30
// that has no property (docs/systems/stats.md). Entries are exported and imported through the value
// property of GetDailyEconomyInfo's return value, which is the same map type. Game thread only.
#include "core/sync/ChartSync.h"
#include "game/engine/CachedObject.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace RC::Unreal
{
class UObject;
class FProperty;
} // namespace RC::Unreal

namespace gsscoop::game
{

class EconomyChart
{
  public:
    // Compares the class, the map's types and the game code that reads the map with what they were in
    // build 22000268; one warning and false if anything differs, and nothing is touched after that.
    bool check_layout();
    bool ok() const { return m_ok; }

    RC::Unreal::UObject* economy(double now);
    // nullopt if the map doesn't look like one
    std::optional<core::ChartScan> scan(RC::Unreal::UObject* economy) const;
    // A number that changes when scan() would read other keys or totals; nullopt where scan() gives nothing.
    std::optional<std::uint64_t> stamp(RC::Unreal::UObject* economy) const;
    std::optional<std::string> export_entry(RC::Unreal::UObject* economy, std::string_view key) const;
    // An entry that is already in the map.
    bool write_entry(RC::Unreal::UObject* economy, std::string_view key, std::string_view text) const;
    // The whole map; left as it was if the text doesn't import.
    bool write_all(RC::Unreal::UObject* economy, std::string_view map_text) const;
    // An entry the map doesn't have yet, added at the end.
    bool add_entry(RC::Unreal::UObject* economy, std::string_view key, std::string_view text) const;

  private:
    struct RawMap;

    RawMap* map(RC::Unreal::UObject* economy) const;
    std::uint8_t* find_value(RC::Unreal::UObject* economy, std::string_view key) const;

    SingletonCache m_objects;
    RC::Unreal::FProperty* m_map_prop{};
    RC::Unreal::FProperty* m_value_prop{};
    bool m_ok{};
};

} // namespace gsscoop::game
