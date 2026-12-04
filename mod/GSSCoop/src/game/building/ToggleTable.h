#pragma once
// The doors, levers and switches the host owns (docs/systems/world.md, "Doors, levers and switches").
// Rows go on the wire by index. Game thread only.
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

enum class ApplyArg : std::uint8_t
{
    None,
    Pawn,       // "Pawn": the local player's pawn (SimpleInteraction)
    Instigator, // "Instigator": the local player's pawn
    NewState,   // "NewState": the host's state
};

struct ToggleEntry
{
    std::string_view name;                    // for logs
    const wchar_t* class_name;                // short class name; subclasses count
    std::span<const std::string_view> clicks; // the player's SimpleInteraction, one per Blueprint class
    const wchar_t* state_field;               // a bool or one-byte enum
    bool state_on_game_state;                 // the field is on GSSGameState, not on the actor
    const wchar_t* apply;                     // called on a client's actor to bring it to the host's state
    ApplyArg arg;
    bool write_fallback;                  // write the field if the function didn't change it
    const wchar_t* forward_if;            // a bool on the actor that must be set for the click to go to the
                                          // host; nullptr for always
    std::string_view mute_while_applying; // a Blueprint function a client skips during its apply call while
                                          // the host's customers are shown; empty for none
};

std::span<const ToggleEntry> toggle_entries();

// The state field of the entry: on the actor, or on game_state.
std::optional<std::uint8_t> read_toggle(const ToggleEntry& entry, RC::Unreal::UObject* actor,
                                        RC::Unreal::UObject* game_state);
bool write_toggle(const ToggleEntry& entry, RC::Unreal::UObject* actor, RC::Unreal::UObject* game_state,
                  std::uint8_t state);
bool apply_toggle(const ToggleEntry& entry, RC::Unreal::UObject* actor, RC::Unreal::UObject* pawn, std::uint8_t state);
// As if the player had clicked it.
bool click_toggle(RC::Unreal::UObject* actor, RC::Unreal::UObject* pawn);
bool forwards_click(const ToggleEntry& entry, RC::Unreal::UObject* actor);

} // namespace gsscoop::game
