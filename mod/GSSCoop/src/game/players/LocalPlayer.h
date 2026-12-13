#pragma once
// Finds the local PlayerController and samples its pawn. Game thread only.
#include "core/Types.h"

#include <optional>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>

namespace RC::Unreal
{
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

// The PlayerController that owns a Player (ULocalPlayer), or nullptr. Searches every controller.
RC::Unreal::UObject* find_local_controller();

// Puts the character at pose.pos facing pose.rot's yaw, and turns the controller's camera to pose.rot. False if
// the character couldn't be moved.
bool place_character(RC::Unreal::UObject* pawn, RC::Unreal::UObject* controller, const core::Pose& pose);

class LocalPlayer
{
  public:
    // nullptr during a map load. re-searches at most once a second when the cached one is gone
    RC::Unreal::UObject* controller(double now);

    RC::Unreal::UWorld* world(double now);

    // the controller's pawn, or nullptr
    RC::Unreal::UObject* pawn(double now);
    // The walking character: the pawn, or while the player drives a vehicle the character left standing
    // beside it. nullptr without a pawn.
    RC::Unreal::UObject* character(double now);

    // GSSGameInstance.bIsGameLoading: the pawn exists a moment before the save's money, clock and other
    // state are applied. nullopt if the flag can't be read.
    std::optional<bool> game_loading(double now);

    // Short world name, e.g. "DemoMapka" or "Menu_Map4"; empty if there is no world.
    std::string map_name(double now);

    // velocity comes from position deltas; nullopt without a pawn
    std::optional<core::Pose> sample(double now);

    // Puts the pawn at pose.pos facing pose.rot's yaw, and turns the camera with it. false without a pawn.
    bool teleport(const core::Pose& pose, double now);

  private:
    RC::Unreal::FWeakObjectPtr m_controller;
    double m_next_search{};
    core::Vec3 m_prev_pos{};
    double m_prev_time{};
    bool m_has_prev{};
};

} // namespace gsscoop::game
