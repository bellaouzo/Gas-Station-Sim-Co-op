#include "HudStyle.h"

#include "core/sync/PlayerStyles.h"

#include <map>

namespace gsscoop::game
{
namespace
{

std::map<core::PlayerId, std::uint32_t> g_colors;

Color opaque(std::uint32_t rgb)
{
    return hex(rgb << 8 | 0xFF);
}

} // namespace

Color player_color(core::PlayerId id)
{
    if (id == core::k_no_player)
    {
        return k_text_3;
    }
    if (const auto it = g_colors.find(id); it != g_colors.end())
    {
        return opaque(it->second);
    }
    return opaque(core::colour_rgb(core::default_colour(id)).value_or(0xA1A1AA));
}

void set_player_color(core::PlayerId id, std::optional<std::uint32_t> rgb)
{
    if (rgb)
    {
        g_colors[id] = *rgb;
    }
    else
    {
        g_colors.erase(id);
    }
}

void clear_player_colors()
{
    g_colors.clear();
}

} // namespace gsscoop::game
