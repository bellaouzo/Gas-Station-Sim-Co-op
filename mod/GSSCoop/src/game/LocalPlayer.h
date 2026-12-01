#pragma once
// Finds the local PlayerController and samples its pawn. Game thread only.
#include "core/Types.h"

#include <Unreal/FWeakObjectPtr.hpp>

#include <optional>
#include <string>

namespace RC::Unreal
{
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

class LocalPlayer
{
  public:
    // Local PlayerController of the current world, or nullptr (e.g. during a map load).
    // Re-searches at most once per second when the cached one is gone.
    RC::Unreal::UObject* controller(double now);

    RC::Unreal::UWorld* world(double now);

    // Short world name, e.g. "DemoMapka" or "Menu_Map4"; empty if there is no world.
    std::string map_name(double now);

    // Current pawn pose (velocity derived from position deltas), or nullopt without a pawn.
    std::optional<core::Pose> sample(double now);

  private:
    RC::Unreal::FWeakObjectPtr m_controller;
    double m_next_search{};
    core::Vec3 m_prev_pos{};
    double m_prev_time{};
    bool m_has_prev{};
};

} // namespace gsscoop::game
