#pragma once
// What the overlay draws, set once per tick.
#include "core/Types.h"
#include "core/UiState.h"

#include <string>
#include <vector>

namespace gsscoop::game
{

struct NameTag
{
    float x, y, z; // world position above the head
    std::string name;
    core::PlayerId id{};
    std::string activity; // a second line while the player checks out or fuels, else empty
};

struct OverlayFrame
{
    core::UiState::StatusView status;      // mode Off draws no bar
    std::vector<core::ToastView> toasts;   // oldest first
    std::vector<core::PlayerView> players; // shown while the list key is held
    std::vector<NameTag> name_tags;
};

} // namespace gsscoop::game
