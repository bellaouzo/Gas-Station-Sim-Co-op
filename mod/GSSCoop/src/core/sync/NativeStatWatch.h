#pragma once
#include "core/protocol/StatMessages.h"
#include "StatCreditBook.h"

#include <array>
#include <cstdint>
#include <vector>

namespace gsscoop::core
{

// Client: personal stats a native adds to the player's own StatKeeper by calling UStatKeeper::AddValue
// directly, which the UFunction hook never sees (FuelStation:FinishFuelMiniGame adds TIP_TIMES that way).
// The counts are read around the call; adds the hook saw meanwhile are left to the hook.
class NativeStatWatch
{
  public:
    // Nested calls are counted; only the outermost one reads.
    void begin(const StatValues& before);
    bool active() const { return m_depth > 0; }
    void on_hooked(std::uint8_t stat, float amount);
    // What to send as StatAdded once the outermost call ends; empty before that.
    std::vector<StatAddedMsg> end(const StatValues& after);
    void reset();

  private:
    int m_depth{};
    StatValues m_before{};
    std::array<float, k_stat_count> m_hooked{};
};

} // namespace gsscoop::core
