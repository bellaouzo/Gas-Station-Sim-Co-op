#pragma once
// What the overlay draws, set once per tick.
#include "core/sync/ChatSync.h"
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
    std::vector<core::ChatLineView> chat; // oldest first
    bool chat_open{};                     // the chat box is open, so the panel shows its history
};

} // namespace gsscoop::game
