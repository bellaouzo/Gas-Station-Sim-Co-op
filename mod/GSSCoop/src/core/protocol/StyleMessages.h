#pragma once
// How each player looks to the others: a colour and a character (core/sync/PlayerStyles.h); part of the
// Message variant in Protocol.h.
#include "core/Types.h"
#include "core/Version.h"
#include "MsgType.h"

#include <algorithm>
#include <cstdint>
#include <tuple>
#include <vector>

namespace gsscoop::core
{

// 0 is Auto on both: the host picks a colour nobody else has, and the character picked by player id.
inline constexpr std::uint8_t k_style_auto = 0;
inline constexpr std::uint8_t k_colour_count = 8;
inline constexpr std::uint8_t k_body_count = 4;

inline bool valid_colour(std::uint8_t colour)
{
    return colour <= k_colour_count;
}

inline bool valid_body(std::uint8_t body)
{
    return body <= k_body_count;
}

struct PlayerStyle
{
    PlayerId id{k_no_player};
    std::uint8_t colour{k_style_auto}; // never Auto in a PlayerStyles
    std::uint8_t body{k_style_auto};

    static constexpr auto k_fields = std::tuple{&PlayerStyle::id, &PlayerStyle::colour, &PlayerStyle::body};
    bool operator==(const PlayerStyle&) const = default;
};

// Client: what its player chose, at the start of a session and whenever it changes.
struct StyleChoiceMsg
{
    static constexpr MsgType k_type = MsgType::StyleChoice;
    static constexpr Direction k_dir = Direction::ToHost;
    std::uint8_t colour{k_style_auto};
    std::uint8_t body{k_style_auto};

    static constexpr auto k_fields = std::tuple{&StyleChoiceMsg::colour, &StyleChoiceMsg::body};
    bool valid() const { return valid_colour(colour) && valid_body(body); }
};

// Host: every player's colour and character, the host's too, to all whenever one changes.
struct PlayerStylesMsg
{
    static constexpr MsgType k_type = MsgType::PlayerStyles;
    static constexpr Direction k_dir = Direction::ToClient;
    std::vector<PlayerStyle> players;

    static constexpr auto k_fields = std::tuple{&PlayerStylesMsg::players};
    bool valid() const
    {
        return players.size() <= static_cast<std::size_t>(k_max_players) &&
               std::all_of(players.begin(), players.end(), [](const PlayerStyle& p) {
                   return p.id != k_no_player && p.colour != k_style_auto && valid_colour(p.colour) &&
                          valid_body(p.body);
               });
    }
};

} // namespace gsscoop::core
