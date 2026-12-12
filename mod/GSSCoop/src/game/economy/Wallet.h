#pragma once
#include "game/engine/CachedObject.h"

#include <optional>
#include <Unreal/FWeakObjectPtr.hpp>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

// The local player's money, which the game keeps on its GSSPlayerState.
class Wallet
{
  public:
    std::optional<float> read(double now);
    // Through AddMoney / SubtractMoney so the HUD updates, with economy tracking off so the PC charts
    // don't count money that was already counted on another machine.
    bool add(float delta, double now);
    // The local controller's GSSPlayerState, which also holds the credits; null while there is none.
    RC::Unreal::UObject* player_state(double now);

  private:
    RC::Unreal::FWeakObjectPtr m_state;
    SingletonCache m_economy;
    double m_next_search{};
    bool m_read_warned{};
    bool m_write_warned{};
};

} // namespace gsscoop::game
