#pragma once
// Collectible cards lying in the level (docs/systems/collectibles.md); part of the Message variant in Protocol.h.
#include "MsgType.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <tuple>
#include <vector>

namespace gsscoop::core
{

// Strings carry a u8 length.
inline constexpr std::size_t k_max_card_path = 255;
inline constexpr std::size_t k_max_taken_cards = 64;

// Host: every placed card picked up in its world (its CollectibleItemsManager.RemovedCards), by object path,
// on change and to joiners.
struct CollectiblesTakenMsg
{
    static constexpr MsgType k_type = MsgType::CollectiblesTaken;
    static constexpr Direction k_dir = Direction::ToClient;
    std::vector<std::string> cards;

    static constexpr auto k_fields = std::tuple{&CollectiblesTakenMsg::cards};
    bool valid() const
    {
        return cards.size() <= k_max_taken_cards && std::all_of(cards.begin(), cards.end(), [](const std::string& c) {
                   return !c.empty() && c.size() <= k_max_card_path;
               });
    }
};

} // namespace gsscoop::core
