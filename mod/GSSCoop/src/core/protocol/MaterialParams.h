#pragma once
// Overridden parameters of a dynamic material instance, as sent for car paint and register dirt.
#include <cmath>
#include <cstddef>
#include <string>
#include <tuple>
#include <vector>

namespace gsscoop::core
{

inline constexpr std::size_t k_max_param_name = 64;

inline bool valid_param_name(const std::string& name)
{
    return !name.empty() && name.size() <= k_max_param_name;
}

struct PaintColor
{
    std::string name;
    float r{}, g{}, b{}, a{};

    static constexpr auto k_fields =
        std::tuple{&PaintColor::name, &PaintColor::r, &PaintColor::g, &PaintColor::b, &PaintColor::a};
    bool valid() const { return !name.empty(); }
};

struct PaintScalar
{
    std::string name;
    float value{};

    static constexpr auto k_fields = std::tuple{&PaintScalar::name, &PaintScalar::value};
    bool valid() const { return !name.empty(); }
};

// One material's overrides.
struct MaterialLook
{
    std::vector<PaintColor> colors;
    std::vector<PaintScalar> scalars;

    static constexpr std::size_t k_max_params = 32;
    static constexpr auto k_fields = std::tuple{&MaterialLook::colors, &MaterialLook::scalars};
    bool empty() const { return colors.empty() && scalars.empty(); }
    bool valid() const
    {
        if (colors.size() > k_max_params || scalars.size() > k_max_params)
        {
            return false;
        }
        for (const auto& c : colors)
        {
            if (!valid_param_name(c.name) || !std::isfinite(c.r) || !std::isfinite(c.g) || !std::isfinite(c.b) ||
                !std::isfinite(c.a))
            {
                return false;
            }
        }
        for (const auto& s : scalars)
        {
            if (!valid_param_name(s.name) || !std::isfinite(s.value))
            {
                return false;
            }
        }
        return true;
    }
};

} // namespace gsscoop::core
