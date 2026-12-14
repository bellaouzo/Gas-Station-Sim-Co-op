#pragma once
// The pure part of collectible card sync (docs/systems/collectibles.md). A placed card is taken once, by
// whoever reaches the host first; the host's list says which are gone.
#include "core/protocol/ActionMessages.h"
#include "core/protocol/CollectibleMessages.h"
#include "core/Types.h"

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace gsscoop::core
{

// Client: its player clicked a placed card. Args: CollectibleTake. Denied data: one byte, the CardRefusal.
inline constexpr ActionId k_action_take_collectible = 201;

struct CollectibleTake
{
    std::string card;       // the card actor's object path
    std::string card_class; // its class path, for the host's record when the host hasn't loaded that level

    static constexpr auto k_fields = std::tuple{&CollectibleTake::card, &CollectibleTake::card_class};
    bool valid() const
    {
        return !card.empty() && card.size() <= k_max_card_path && !card_class.empty() &&
               card_class.size() <= k_max_card_path;
    }
};

Bytes encode_take(const CollectibleTake& take);
std::optional<CollectibleTake> decode_take(std::span<const std::uint8_t> data);

enum class CardRefusal : std::uint8_t
{
    None,
    Taken,    // someone picked it up first
    NotACard, // the path isn't a placed card in the host's world
};

const char* card_refusal_text(CardRefusal why);
Bytes encode_card_refusal(CardRefusal why);
// None for empty or unreadable data.
CardRefusal decode_card_refusal(std::span<const std::uint8_t> data);

// A soft object path's two parts as one object path, the asset path and the sub path joined by ':':
// "/Game/Maps/Demo_map_Environment.Demo_map_Environment:PersistentLevel.CollectibleCard_BP_Child007_2".
// An empty sub path gives the asset path alone.
std::string join_soft_path(std::string_view asset, std::string_view sub);
// The reverse, split at the first ':'.
std::pair<std::string, std::string> split_soft_path(std::string_view path);
// An actor placed in a level whose name is a collectible card Blueprint's ("CollectibleCard_BP_Child007_2").
bool is_card_path(std::string_view path);

class CollectibleSync
{
  public:
    static constexpr double k_ask_timeout = 15.0;

    // true the first time a card is taken
    bool take(const std::string& card);
    const std::vector<std::string>& taken() const { return m_taken; }
    bool is_taken(const std::string& card) const { return m_paths.contains(card); }
    // A whole list (the host's message, or a manager's RemovedCards); returns the cards that were new here,
    // in the list's order.
    std::vector<std::string> add_all(const std::vector<std::string>& list);

    // client: true when a request for this card may go out: not taken, and none waiting for an answer
    bool ask(const std::string& card, double now);
    bool asking(const std::string& card, double now) const;
    void answered(const std::string& card) { m_asks.erase(card); }

    void reset();

  private:
    std::vector<std::string> m_taken;
    std::set<std::string> m_paths;
    std::map<std::string, double> m_asks; // card, when asked
};

} // namespace gsscoop::core
