#pragma once
// The gas station roof and floors as the hammer changes them, and what the local player's hammer has open.
// Game thread only.
#include "core/Every.h"
#include "core/protocol/HammerMessages.h"
#include "LevelStreams.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

// AHammer.EditingType (EHammerEditType). A floor is edited as a wall.
enum class HammerEdit : std::uint8_t
{
    None = 0,
    Queue = 1,
    Roof = 2,
    Wall = 3,
};

struct HammerOpen
{
    HammerEdit edit{HammerEdit::None};
    RC::Unreal::UObject* floor_actor{}; // when edit is Wall
    std::optional<std::uint8_t> floor;  // its kind
    RC::Unreal::UObject* cash_desk{};   // when edit is Queue
};

// What the hammer the local player holds has open; pawn is the local player.
HammerOpen hammer_open(RC::Unreal::UObject* pawn);

class HammerEdits
{
  public:
    // False, after one error line, if the hammer or the roof aren't laid out as expected.
    static bool check_layout(std::string_view system);

    void clear();

    // hammer_open, keeping the floor it has open as that kind's reference floor.
    HammerOpen open(RC::Unreal::UObject* pawn);

    // ACentralShop.RoofLevelName.
    std::optional<std::string> roof(double now);
    // What a confirmed roof swap does: streams the new roof in and the old one out, swaps them in
    // UnlockedMaps (which the save keeps) and sets RoofLevelName.
    bool set_roof(const std::string& level, double now, std::string& why);

    // The material on a kind of floor: the floor last opened in the local hammer, else the last one with the
    // tag, as the save does.
    std::optional<std::string> floor(std::uint8_t kind, double now);
    // Puts the material on every floor with the tag, as GSSGameInstance:LoadFloorMaterial does.
    bool set_floor(std::uint8_t kind, const std::string& material, double now, std::string& why);

  private:
    struct Floors
    {
        std::vector<RC::Unreal::FWeakObjectPtr> actors;
        RC::Unreal::FWeakObjectPtr last_opened;
    };

    RC::Unreal::UObject* game_state();
    void rescan_floors(double now);
    std::vector<RC::Unreal::UObject*> floor_actors(std::uint8_t kind, double now);

    LevelStreams m_streams;
    RC::Unreal::FWeakObjectPtr m_game_state;
    std::array<Floors, core::k_floor_kinds> m_floors;
    core::Every m_floor_scan{5.0};
};

} // namespace gsscoop::game
