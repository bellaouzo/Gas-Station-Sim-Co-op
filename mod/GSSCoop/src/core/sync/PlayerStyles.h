#pragma once
// Players' colours and characters (docs/systems/players.md, "Colours and characters"). The host keeps every
// player's choice and settles the Auto colours, so two players only share a colour if both picked it.
#include "core/protocol/StyleMessages.h"
#include "core/Types.h"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string_view>
#include <vector>

namespace gsscoop::core
{

struct PaletteColour
{
    const char* name;  // as GSSCoop.ini spells it
    std::uint32_t rgb; // 0xRRGGBB, sRGB
};

struct Body
{
    const char* name; // as GSSCoop.ini spells it
    const char* label;
    const char* class_path;
};

// Wire value 1 is the first entry. The first four are the colours players had by id before they could pick.
inline constexpr std::array<PaletteColour, k_colour_count> k_palette{{
    {"Orange", 0xF88F14},
    {"Blue", 0x38BDF8},
    {"Pink", 0xF472B6},
    {"Lime", 0xA3E635},
    {"Purple", 0xA78BFA},
    {"Teal", 0x2DD4BF},
    {"Yellow", 0xFDE047},
    {"Red", 0xF87171},
}};

// The characters no NPC is spawned as, so a player is never mistaken for a customer. Auto picks one by id.
inline constexpr std::array<Body, k_body_count> k_bodies{{
    {"Hoodie", "Man in a hoodie", "/Game/Blueprints/AICharacters/Customer_ma_Hoodie01_v01.Customer_ma_Hoodie01_v01_C"},
    {"Tshirt", "Woman in a T-shirt",
     "/Game/Blueprints/AICharacters/Customer_fe_Tshirt02_v01.Customer_fe_Tshirt02_v01_C"},
    {"Party", "Party guy", "/Game/Blueprints/AICharacters/AIHuman_NBM_Male_BP.AIHuman_NBM_Male_BP_C"},
    {"Top", "Woman in a top", "/Game/Blueprints/AICharacters/AIHuman_NBM_Female_BP.AIHuman_NBM_Female_BP_C"},
}};

// Auto or a name from the lists above, in any case; nullopt for anything else.
std::optional<std::uint8_t> colour_from_name(std::string_view name);
std::optional<std::uint8_t> body_from_name(std::string_view name);
// "Auto" for Auto and anything out of range.
const char* colour_name(std::uint8_t colour);
const char* body_name(std::uint8_t body);
const char* body_label(std::uint8_t body);
const char* body_class(std::uint8_t body); // empty for Auto
std::optional<std::uint32_t> colour_rgb(std::uint8_t colour);

// The colour a player shows until the host says: the palette in id order, so the host is orange.
std::uint8_t default_colour(PlayerId id);
// id's default, or the next colour after it that nobody in taken has; the default if every one is taken.
std::uint8_t pick_free_colour(PlayerId id, const std::set<std::uint8_t>& taken);
// Auto, then each choice in turn, then Auto again: what a menu row shows on each click.
std::uint8_t next_colour(std::uint8_t colour);
std::uint8_t next_body(std::uint8_t body);

// Host: every player's choice. Out-of-range values count as Auto.
class StyleBook
{
  public:
    void choose(PlayerId id, std::uint8_t colour, std::uint8_t body);
    void remove(PlayerId id);
    void clear() { m_choices.clear(); }
    bool has(PlayerId id) const { return m_choices.contains(id); }
    std::size_t size() const { return m_choices.size(); }

    // Each player's colour and character, by id. Chosen colours are kept as they are; each Auto player, in
    // id order, gets a free one.
    std::vector<PlayerStyle> settle() const;

  private:
    struct Choice
    {
        std::uint8_t colour{k_style_auto};
        std::uint8_t body{k_style_auto};
    };
    std::map<PlayerId, Choice> m_choices;
};

} // namespace gsscoop::core
