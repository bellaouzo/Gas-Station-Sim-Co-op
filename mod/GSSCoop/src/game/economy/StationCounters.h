#pragma once
// The station counters of core::k_station_counters, read and written in place. Game thread only.
#include "core/sync/StatsSync.h"
#include "game/engine/CachedObject.h"

#include <cstddef>
#include <cstdint>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class StationCounters
{
  public:
    // Logs what doesn't match the dump; those counters then read as missing.
    bool check_layout() const;
    core::CounterReading read(double now);
    bool write(std::uint8_t counter, float value, double now);

  private:
    RC::Unreal::UObject* owner(std::size_t counter, double now);

    SingletonCache m_objects;
};

// Puts TotalMoneyEarned and TotalMoneySpent back after a wallet write of the mod's own, in case the game
// counts it even with tracking off: that money was already counted where it was earned or spent.
class EconomyTotalsHold
{
  public:
    explicit EconomyTotalsHold(RC::Unreal::UObject* economy);
    ~EconomyTotalsHold();
    EconomyTotalsHold(const EconomyTotalsHold&) = delete;
    EconomyTotalsHold& operator=(const EconomyTotalsHold&) = delete;

  private:
    RC::Unreal::UObject* m_economy;
    float m_earned{};
    float m_spent{};
    bool m_read{};
};

inline constexpr const wchar_t* k_economy_class = L"EconomyTrackingSubsystem";

} // namespace gsscoop::game
