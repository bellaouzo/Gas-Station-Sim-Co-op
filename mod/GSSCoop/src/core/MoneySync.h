#pragma once
#include <optional>

namespace gsscoop::core
{

// Spots local wallet changes by comparing each reading with the last known balance. Polling instead of
// hooking because native purchases change the balance without any UFunction call (docs/systems/money.md).
class MoneySync
{
  public:
    static constexpr float k_epsilon = 0.01f;

    // Returns how much the balance changed by itself since the last known value. The first reading only
    // sets the baseline.
    std::optional<float> observe(float local);
    // After the mod changed the wallet itself, so that change isn't reported as a local one.
    void set_known(float balance) { m_known = balance; }
    std::optional<float> known() const { return m_known; }
    void reset() { m_known.reset(); }

  private:
    std::optional<float> m_known;
};

// Rejects deltas no real sale or purchase produces, so one bad packet can't wipe the shared wallet.
bool plausible_money_delta(float delta);

} // namespace gsscoop::core
