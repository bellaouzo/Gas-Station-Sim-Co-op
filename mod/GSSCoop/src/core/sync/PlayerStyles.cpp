#include "PlayerStyles.h"

#include <cctype>
#include <cstddef>

namespace gsscoop::core
{
namespace
{

bool same_name(std::string_view a, std::string_view b)
{
    if (a.size() != b.size())
    {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
        {
            return false;
        }
    }
    return true;
}

std::string_view trimmed(std::string_view text)
{
    const auto first = text.find_first_not_of(" \t");
    if (first == std::string_view::npos)
    {
        return {};
    }
    return text.substr(first, text.find_last_not_of(" \t") - first + 1);
}

template <class List> std::optional<std::uint8_t> find_name(const List& list, std::string_view name)
{
    name = trimmed(name);
    if (name.empty() || same_name(name, "Auto"))
    {
        return k_style_auto;
    }
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        if (same_name(name, list[i].name))
        {
            return static_cast<std::uint8_t>(i + 1);
        }
    }
    return std::nullopt;
}

std::uint8_t next_of(std::uint8_t value, std::uint8_t count)
{
    return value >= count ? k_style_auto : static_cast<std::uint8_t>(value + 1);
}

} // namespace

std::optional<std::uint8_t> colour_from_name(std::string_view name)
{
    return find_name(k_palette, name);
}

std::optional<std::uint8_t> body_from_name(std::string_view name)
{
    return find_name(k_bodies, name);
}

const char* colour_name(std::uint8_t colour)
{
    return colour >= 1 && colour <= k_colour_count ? k_palette[colour - 1].name : "Auto";
}

const char* body_name(std::uint8_t body)
{
    return body >= 1 && body <= k_body_count ? k_bodies[body - 1].name : "Auto";
}

const char* body_label(std::uint8_t body)
{
    return body >= 1 && body <= k_body_count ? k_bodies[body - 1].label : "Auto";
}

const char* body_class(std::uint8_t body)
{
    return body >= 1 && body <= k_body_count ? k_bodies[body - 1].class_path : "";
}

std::optional<std::uint32_t> colour_rgb(std::uint8_t colour)
{
    if (colour < 1 || colour > k_colour_count)
    {
        return std::nullopt;
    }
    return k_palette[colour - 1].rgb;
}

std::uint8_t default_colour(PlayerId id)
{
    const unsigned slot = id > 0 ? id - 1u : 0u;
    return static_cast<std::uint8_t>(slot % k_colour_count + 1);
}

std::uint8_t pick_free_colour(PlayerId id, const std::set<std::uint8_t>& taken)
{
    const std::uint8_t first = default_colour(id);
    for (std::uint8_t step = 0; step < k_colour_count; ++step)
    {
        const auto colour = static_cast<std::uint8_t>((first - 1 + step) % k_colour_count + 1);
        if (!taken.contains(colour))
        {
            return colour;
        }
    }
    return first;
}

std::uint8_t next_colour(std::uint8_t colour)
{
    return next_of(colour, k_colour_count);
}

std::uint8_t next_body(std::uint8_t body)
{
    return next_of(body, k_body_count);
}

void StyleBook::choose(PlayerId id, std::uint8_t colour, std::uint8_t body)
{
    if (id == k_no_player)
    {
        return;
    }
    m_choices[id] = Choice{valid_colour(colour) ? colour : k_style_auto, valid_body(body) ? body : k_style_auto};
}

void StyleBook::remove(PlayerId id)
{
    m_choices.erase(id);
}

std::vector<PlayerStyle> StyleBook::settle() const
{
    std::set<std::uint8_t> taken;
    for (const auto& [id, choice] : m_choices)
    {
        if (choice.colour != k_style_auto)
        {
            taken.insert(choice.colour);
        }
    }
    std::vector<PlayerStyle> styles;
    for (const auto& [id, choice] : m_choices)
    {
        std::uint8_t colour = choice.colour;
        if (colour == k_style_auto)
        {
            colour = pick_free_colour(id, taken);
            taken.insert(colour);
        }
        styles.push_back(PlayerStyle{id, colour, choice.body});
    }
    return styles;
}

} // namespace gsscoop::core
