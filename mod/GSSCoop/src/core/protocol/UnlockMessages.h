#pragma once
// Unlock tags (docs/systems/building.md, "Implemented: unlock tags"); part of the Message variant in Protocol.h.
#include "MsgType.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

namespace gsscoop::core
{

// A list on the wire holds at most 255 entries.
inline constexpr std::size_t k_max_unlock_tags = 255;

// EUnlockableGameplayStuffState
inline constexpr std::uint8_t k_stuff_locked = 0;
inline constexpr std::uint8_t k_stuff_unlocked = 1;
// EUnlockableUIState
inline constexpr std::uint8_t k_ui_hidden = 0;
inline constexpr std::uint8_t k_ui_locked = 1;
inline constexpr std::uint8_t k_ui_unlocked = 2;

// One FUnlockableGameplayStuffState or FUnlockableUIState: the gameplay tag's name and its state.
struct UnlockTag
{
    std::string tag;
    std::uint8_t state{};

    static constexpr auto k_fields = std::tuple{&UnlockTag::tag, &UnlockTag::state};
    bool valid() const { return !tag.empty() && state <= k_ui_unlocked; }

    bool operator==(const UnlockTag&) const = default;
};

// Host: every tag in ActionManagerSubsystem.UnlockableGameplayStuffStates and UnlockableUIStates, on change
// and to joiners.
struct UnlockTagsMsg
{
    static constexpr MsgType k_type = MsgType::UnlockTags;
    static constexpr Direction k_dir = Direction::ToClient;
    std::vector<UnlockTag> gameplay;
    std::vector<UnlockTag> ui;

    static constexpr auto k_fields = std::tuple{&UnlockTagsMsg::gameplay, &UnlockTagsMsg::ui};
    bool valid() const
    {
        for (const auto& t : gameplay)
        {
            if (t.state > k_stuff_unlocked)
            {
                return false;
            }
        }
        return true;
    }
};

} // namespace gsscoop::core
