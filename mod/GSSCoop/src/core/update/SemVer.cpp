#include "SemVer.h"

#include <charconv>

namespace gsscoop::core
{
namespace
{

bool all_digits(std::string_view s)
{
    if (s.empty())
    {
        return false;
    }
    for (const char c : s)
    {
        if (c < '0' || c > '9')
        {
            return false;
        }
    }
    return true;
}

bool identifier_chars(std::string_view s)
{
    if (s.empty())
    {
        return false;
    }
    for (const char c : s)
    {
        const bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-';
        if (!ok)
        {
            return false;
        }
    }
    return true;
}

std::optional<std::uint32_t> number(std::string_view s)
{
    if (!all_digits(s) || (s.size() > 1 && s[0] == '0'))
    {
        return std::nullopt;
    }
    std::uint32_t value{};
    const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), value);
    if (ec != std::errc{} || end != s.data() + s.size())
    {
        return std::nullopt;
    }
    return value;
}

std::vector<std::string_view> split(std::string_view s, char sep)
{
    std::vector<std::string_view> parts;
    std::size_t start = 0;
    while (true)
    {
        const std::size_t at = s.find(sep, start);
        parts.push_back(s.substr(start, at == std::string_view::npos ? std::string_view::npos : at - start));
        if (at == std::string_view::npos)
        {
            return parts;
        }
        start = at + 1;
    }
}

int compare_identifier(std::string_view a, std::string_view b)
{
    const bool a_num = all_digits(a);
    const bool b_num = all_digits(b);
    if (a_num && b_num)
    {
        if (a.size() != b.size())
        {
            return a.size() < b.size() ? -1 : 1;
        }
        return a.compare(b);
    }
    if (a_num != b_num)
    {
        return a_num ? -1 : 1; // numeric identifiers sort before alphanumeric ones
    }
    return a.compare(b);
}

} // namespace

std::optional<SemVer> parse_semver(std::string_view text)
{
    if (!text.empty() && (text[0] == 'v' || text[0] == 'V'))
    {
        text.remove_prefix(1);
    }
    if (const std::size_t plus = text.find('+'); plus != std::string_view::npos)
    {
        for (const auto part : split(text.substr(plus + 1), '.'))
        {
            if (!identifier_chars(part))
            {
                return std::nullopt;
            }
        }
        text = text.substr(0, plus);
    }
    std::string_view pre;
    if (const std::size_t dash = text.find('-'); dash != std::string_view::npos)
    {
        pre = text.substr(dash + 1);
        text = text.substr(0, dash);
        if (pre.empty())
        {
            return std::nullopt;
        }
    }
    const auto core_parts = split(text, '.');
    if (core_parts.size() != 3)
    {
        return std::nullopt;
    }
    const auto major = number(core_parts[0]);
    const auto minor = number(core_parts[1]);
    const auto patch = number(core_parts[2]);
    if (!major || !minor || !patch)
    {
        return std::nullopt;
    }
    SemVer v{*major, *minor, *patch, {}};
    if (!pre.empty())
    {
        for (const auto part : split(pre, '.'))
        {
            if (!identifier_chars(part) || (all_digits(part) && part.size() > 1 && part[0] == '0'))
            {
                return std::nullopt;
            }
            v.pre.emplace_back(part);
        }
    }
    return v;
}

int compare_semver(const SemVer& a, const SemVer& b)
{
    if (a.major != b.major)
    {
        return a.major < b.major ? -1 : 1;
    }
    if (a.minor != b.minor)
    {
        return a.minor < b.minor ? -1 : 1;
    }
    if (a.patch != b.patch)
    {
        return a.patch < b.patch ? -1 : 1;
    }
    if (a.pre.empty() != b.pre.empty())
    {
        return a.pre.empty() ? 1 : -1; // a pre-release comes before its release
    }
    for (std::size_t i = 0; i < a.pre.size() && i < b.pre.size(); ++i)
    {
        if (const int c = compare_identifier(a.pre[i], b.pre[i]); c != 0)
        {
            return c < 0 ? -1 : 1;
        }
    }
    if (a.pre.size() != b.pre.size())
    {
        return a.pre.size() < b.pre.size() ? -1 : 1;
    }
    return 0;
}

bool is_newer_version(std::string_view a, std::string_view b)
{
    const auto va = parse_semver(a);
    const auto vb = parse_semver(b);
    return va && vb && compare_semver(*va, *vb) > 0;
}

std::string tag_version(std::string_view tag)
{
    if (!parse_semver(tag))
    {
        return {};
    }
    if (tag[0] == 'v' || tag[0] == 'V')
    {
        tag.remove_prefix(1);
    }
    return std::string(tag);
}

} // namespace gsscoop::core
