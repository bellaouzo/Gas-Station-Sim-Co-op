#pragma once
#include <optional>
#include <utility>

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
    void reset()
    {
        m_known.reset();
        m_held.reset();
    }

    // A host balance that arrived while the wallet couldn't be read. Only the latest is kept, and it is
    // applied once the wallet reads again, since the host resends only when its balance changes.
    void hold(float balance) { m_held = balance; }
    std::optional<float> held() const { return m_held; }
    std::optional<float> take_held() { return std::exchange(m_held, std::nullopt); }

  private:
    std::optional<float> m_known;
    std::optional<float> m_held;
};

// Rejects deltas no real sale or purchase produces, so one bad packet can't wipe the shared wallet.
bool plausible_money_delta(float delta);

// A client watches its wallet only once the session is active: nothing it sends reaches the host before
// Welcome, and the host's first MoneyState sets the balance anyway.
bool watch_wallet(bool host, bool session_active);

} // namespace gsscoop::core
