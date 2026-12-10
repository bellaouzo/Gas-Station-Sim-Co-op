#pragma once
// Doors, levers and switches placed in the world (docs/systems/world.md); part of the Message variant.
#include "Checks.h"
#include "core/Types.h"
#include "MsgType.h"

#include <cstdint>
#include <tuple>
#include <vector>

namespace gsscoop::core
{

inline constexpr std::uint8_t k_max_toggle_rows = 32;

// row: the index in the mod's toggle table. Actors are named by where they stand, since some are child
// actors whose names differ between machines.
struct ToggleState
{
    std::uint8_t row{};
    Vec3 pos;
    std::uint8_t state{};

    static constexpr auto k_fields = std::tuple{&ToggleState::row, &ToggleState::pos, &ToggleState::state};
    bool valid() const { return row < k_max_toggle_rows && plausible_pos(pos); }
};

struct WorldTogglesMsg
{
    static constexpr MsgType k_type = MsgType::WorldToggles;
    static constexpr Direction k_dir = Direction::ToClient;
    std::vector<ToggleState> toggles;

    static constexpr auto k_fields = std::tuple{&WorldTogglesMsg::toggles};
    bool valid() const { return !toggles.empty(); }
};

} // namespace gsscoop::core
