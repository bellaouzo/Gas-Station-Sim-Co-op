#pragma once
// Finds the right hand on each puppet's skeleton for ToolCarry. Game thread only.
#include "core/Types.h"

#include <map>
#include <optional>
#include <Unreal/FWeakObjectPtr.hpp>
#include <Unreal/NameTypes.hpp>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

class PuppetHands
{
  public:
    // Where the puppet's right hand is now. Empty for the fallback cube or a skeleton without one.
    std::optional<core::Vec3> right_hand(core::PlayerId id, RC::Unreal::UObject* puppet);
    void forget(core::PlayerId id) { m_hands.erase(id); }
    void clear() { m_hands.clear(); }

  private:
    struct Hand
    {
        RC::Unreal::FWeakObjectPtr puppet;
        RC::Unreal::FWeakObjectPtr mesh;
        RC::Unreal::FName bone;
        bool found{};
    };

    static Hand find(core::PlayerId id, RC::Unreal::UObject* puppet);

    std::map<core::PlayerId, Hand> m_hands;
};

} // namespace gsscoop::game
