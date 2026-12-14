#include "Markers.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace gsscoop::core
{
namespace
{

constexpr float k_deg = 3.14159265f / 180.f;
// Room for the camera above the player, the player walking on while the marker travels, and lag.
constexpr float k_reach_slack = 1500.f;

struct Category
{
    std::string_view base;
    std::string_view name;
};

// The game's product base classes (AGasStationProduct children) and what a marker calls them.
constexpr Category k_products[] = {
    {"FoodBase", "Food"},
    {"SoftDrink", "Soft drink"},
    {"AlcoholBase", "Alcohol"},
    {"CiggaretBase", "Cigarettes"},
    {"CarCare", "Car care"},
    {"Cap", "Cap"},
    {"Toy", "Toy"},
    {"TeddyBear", "Soft toy"},
    {"NewsPaper", "Newspaper"},
    {"IceCream", "Ice cream"},
    {"Pastries", "Pastry"},
    {"Glasses", "Glasses"},
};

bool has(const std::vector<std::string>& classes, std::string_view name)
{
    return std::ranges::find(classes, name) != classes.end();
}

bool starts(std::string_view text, std::string_view prefix)
{
    return text.substr(0, prefix.size()) == prefix;
}

// "BigStandSoftDrinks_lvl1_C" holds soft drinks; "00_Stand_C" and other shelves say nothing.
std::string shelf_goods(std::string_view own)
{
    own = own.substr(0, own.find('_'));
    if (const auto lvl = own.find("lvl"); lvl != std::string_view::npos)
    {
        own = own.substr(0, lvl);
    }
    for (const std::string_view size : {"Big", "Small", "Middle"})
    {
        if (starts(own, size))
        {
            own.remove_prefix(size.size());
            break;
        }
    }
    if (!starts(own, "Stand"))
    {
        return {};
    }
    own.remove_prefix(5);
    if (own.empty() || !std::isupper(static_cast<unsigned char>(own[0])))
    {
        return {};
    }
    return spaced_words(own);
}

MarkerTarget product_target(const std::vector<std::string>& classes)
{
    for (const Category& c : k_products)
    {
        if (has(classes, c.base))
        {
            return {MarkerKind::Product, std::string(c.name)};
        }
    }
    if (has(classes, "VehiclePart"))
    {
        return {MarkerKind::CarPart, {}};
    }
    if (has(classes, "GasStationProduct"))
    {
        return {MarkerKind::Product, {}};
    }
    return {};
}

} // namespace

MarkerTarget marker_target(const std::vector<std::string>& classes)
{
    if (classes.empty())
    {
        return {};
    }
    // TrashItemBase is an AProduct, so trash goes first.
    if (has(classes, "TrashBin"))
    {
        return {MarkerKind::Bin, {}};
    }
    if (has(classes, "TrashItemBase") || has(classes, "00_TrashItem_C"))
    {
        return {MarkerKind::Trash, {}};
    }
    if (has(classes, "FuelStation") || has(classes, "FuelPistolBase"))
    {
        return {MarkerKind::Pump, {}};
    }
    if (has(classes, "CashShop"))
    {
        return {MarkerKind::Register, {}};
    }
    if (has(classes, "CarWashStation"))
    {
        return {MarkerKind::CarWash, {}};
    }
    if (has(classes, "WheeledVehicle"))
    {
        return {MarkerKind::Car, {}};
    }
    if (has(classes, "AICharacterBase"))
    {
        return {has(classes, "Employee_Base_C") ? MarkerKind::Worker : MarkerKind::Customer, {}};
    }
    if (has(classes, "ItemBox"))
    {
        return {MarkerKind::Box, {}};
    }
    if (has(classes, "Shelf"))
    {
        return {MarkerKind::Shelf, shelf_goods(classes.front())};
    }
    return product_target(classes);
}

std::string marker_label(MarkerKind kind, std::string_view detail)
{
    switch (kind)
    {
    case MarkerKind::Spot:
        return {};
    case MarkerKind::Product:
        return detail.empty() ? std::string("Product") : std::string(detail);
    case MarkerKind::Shelf:
        return detail.empty() ? std::string("Shelf") : "Shelf: " + std::string(detail);
    case MarkerKind::Pump:
        return "Pump";
    case MarkerKind::Register:
        return "Register";
    case MarkerKind::Car:
        return "Car";
    case MarkerKind::CarPart:
        return "Car part";
    case MarkerKind::Customer:
        return "Customer";
    case MarkerKind::Worker:
        return "Worker";
    case MarkerKind::Trash:
        return "Trash";
    case MarkerKind::Bin:
        return "Trash bin";
    case MarkerKind::Box:
        return "Box";
    case MarkerKind::CarWash:
        return "Car wash";
    }
    return {};
}

std::string spaced_words(std::string_view camel)
{
    std::string out;
    for (std::size_t i = 0; i < camel.size(); ++i)
    {
        const auto c = static_cast<unsigned char>(camel[i]);
        if (i > 0 && std::isupper(c))
        {
            out += ' ';
            out += static_cast<char>(std::tolower(c));
            continue;
        }
        out += static_cast<char>(c);
    }
    return out;
}

Vec3 look_end(Vec3 from, Rot3 view, float reach)
{
    const float pitch = view.pitch * k_deg, yaw = view.yaw * k_deg;
    const float flat = std::cos(pitch) * reach;
    return {from.x + flat * std::cos(yaw), from.y + flat * std::sin(yaw), from.z + std::sin(pitch) * reach};
}

bool marker_in_reach(Vec3 player, Vec3 marker)
{
    const float dx = marker.x - player.x, dy = marker.y - player.y, dz = marker.z - player.z;
    const float limit = k_marker_reach + k_reach_slack;
    return dx * dx + dy * dy + dz * dz <= limit * limit;
}

void MarkerBoard::place(Marker marker)
{
    const PlayerId owner = marker.owner;
    m_markers.insert_or_assign(owner, std::move(marker));
}

bool MarkerBoard::clear(PlayerId owner)
{
    return m_markers.erase(owner) > 0;
}

void MarkerBoard::expire(double now)
{
    std::erase_if(m_markers, [now](const auto& entry) { return now - entry.second.placed_at >= k_lifetime; });
}

std::vector<Marker> MarkerBoard::active(double now) const
{
    std::vector<Marker> out;
    for (const auto& [owner, marker] : m_markers)
    {
        if (now - marker.placed_at < k_lifetime)
        {
            out.push_back(marker);
        }
    }
    std::ranges::stable_sort(out, {}, &Marker::placed_at);
    return out;
}

bool MarkerBoard::has(PlayerId owner, double now) const
{
    const auto it = m_markers.find(owner);
    return it != m_markers.end() && now - it->second.placed_at < k_lifetime;
}

float MarkerBoard::alpha(const Marker& marker, double now)
{
    const double left = k_lifetime - (now - marker.placed_at);
    return static_cast<float>(std::clamp(left / k_fade, 0.0, 1.0));
}

bool MarkerGate::allow(PlayerId player, double now)
{
    const auto it = m_last.find(player);
    if (it != m_last.end() && now - it->second < m_gap)
    {
        return false;
    }
    m_last[player] = now;
    return true;
}

} // namespace gsscoop::core
