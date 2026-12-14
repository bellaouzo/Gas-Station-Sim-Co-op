#include "CoopWorld.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <chrono>
#include <format>

namespace gsscoop::core
{
namespace
{

constexpr const char* k_month[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

template <class T> bool parse_number(std::string_view text, T& out)
{
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), out);
    return error == std::errc{} && end == text.data() + text.size() && !text.empty();
}

std::string_view trim(std::string_view s)
{
    while (!s.empty() && (s.back() == '\r' || s.back() == ' ' || s.back() == '\t'))
    {
        s.remove_suffix(1);
    }
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t'))
    {
        s.remove_prefix(1);
    }
    return s;
}

// Values are one line each.
std::string one_line(std::string_view text)
{
    std::string out;
    for (const char c : text)
    {
        if (c != '\r' && c != '\n')
        {
            out += c;
        }
    }
    return out;
}

std::string plural(std::int64_t n, const char* unit)
{
    return std::format("{} {}{}", n, unit, n == 1 ? "" : "s");
}

std::string capitalized(std::string text)
{
    if (!text.empty())
    {
        text[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(text[0])));
    }
    return text;
}

// "base map, day 12, $4,310", the parts that are known.
std::string state_text(const WorldMeta& meta, bool with_map)
{
    std::vector<std::string> parts;
    if (with_map && !meta.map.empty())
    {
        parts.push_back(map_text(meta.map));
    }
    if (meta.day)
    {
        parts.push_back(std::format("day {}", *meta.day));
    }
    if (meta.money)
    {
        parts.push_back(money_text(*meta.money));
    }
    std::string out;
    for (const auto& part : parts)
    {
        out += (out.empty() ? "" : ", ") + part;
    }
    return out;
}

} // namespace

std::string format_world_meta(const WorldMeta& meta)
{
    std::string out = std::format("name={}\nmap={}\n", one_line(meta.name), one_line(meta.map));
    if (meta.day)
    {
        out += std::format("day={}\n", *meta.day);
    }
    if (meta.money)
    {
        out += std::format("money={}\n", *meta.money);
    }
    for (const auto& name : meta.players)
    {
        out += std::format("player={}\n", one_line(name));
    }
    for (const auto& name : meta.last_players)
    {
        out += std::format("last_player={}\n", one_line(name));
    }
    out += std::format("created={}\nlast_played={}\n", meta.created, meta.last_played);
    if (!meta.imported_from.empty())
    {
        out += std::format("imported_from={}\n", one_line(meta.imported_from));
    }
    if (!meta.slot.empty())
    {
        out += std::format("slot={}\n", one_line(meta.slot));
    }
    return out;
}

WorldMeta parse_world_meta(std::string_view text)
{
    WorldMeta meta;
    while (!text.empty())
    {
        const auto end = text.find('\n');
        const std::string_view line = trim(text.substr(0, end));
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        const auto eq = line.find('=');
        if (eq == std::string_view::npos)
        {
            continue;
        }
        const std::string_view key = line.substr(0, eq);
        const std::string_view value = line.substr(eq + 1);
        std::int64_t number{};
        if (key == "name")
        {
            meta.name = std::string(value);
        }
        else if (key == "map")
        {
            meta.map = std::string(value);
        }
        else if (key == "day" && parse_number(value, number) && number >= 0 && number < 1000000)
        {
            meta.day = static_cast<std::int32_t>(number);
        }
        else if (key == "money" && parse_number(value, number))
        {
            meta.money = number;
        }
        else if (key == "player" && !value.empty())
        {
            add_names(meta.players, {std::string(value)});
        }
        else if (key == "last_player" && !value.empty())
        {
            add_names(meta.last_players, {std::string(value)});
        }
        else if (key == "created" && parse_number(value, number))
        {
            meta.created = number;
        }
        else if (key == "last_played" && parse_number(value, number))
        {
            meta.last_played = number;
        }
        else if (key == "imported_from")
        {
            meta.imported_from = std::string(value);
        }
        else if (key == "slot")
        {
            meta.slot = std::string(value);
        }
    }
    return meta;
}

bool played_before(const WorldMeta& a, const WorldMeta& b)
{
    const auto latest = [](const WorldMeta& m) { return std::max(m.last_played, m.created); };
    if (latest(a) != latest(b))
    {
        return latest(a) > latest(b);
    }
    return a.created > b.created;
}

std::string clean_world_name(std::string_view typed)
{
    std::string out;
    std::size_t chars = 0;
    for (std::size_t i = 0; i < typed.size() && chars < k_max_world_name;)
    {
        const auto lead = static_cast<unsigned char>(typed[i]);
        const std::size_t length = lead < 0x80           ? 1
                                   : (lead >> 5) == 0x6  ? 2
                                   : (lead >> 4) == 0xE  ? 3
                                   : (lead >> 3) == 0x1E ? 4
                                                         : 0;
        bool whole = length > 0 && i + length <= typed.size();
        for (std::size_t k = 1; whole && k < length; ++k)
        {
            whole = (static_cast<unsigned char>(typed[i + k]) & 0xC0) == 0x80;
        }
        if (!whole)
        {
            ++i; // a broken byte
            continue;
        }
        if (length > 1 || (lead >= 0x20 && lead != 0x7F))
        {
            out.append(typed.substr(i, length));
            ++chars;
        }
        i += length;
    }
    return std::string(trim(out));
}

std::string free_world_name(const std::vector<std::string>& taken)
{
    for (int n = 1;; ++n)
    {
        std::string name = std::format("Co-op world {}", n);
        if (std::find(taken.begin(), taken.end(), name) == taken.end())
        {
            return name;
        }
    }
}

bool valid_world_id(std::string_view id)
{
    return !id.empty() && id.size() <= 40 && id.front() != '-' && std::all_of(id.begin(), id.end(), [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) || c == '-';
    });
}

std::string make_world_id(std::string_view stamp, const std::function<bool(const std::string&)>& taken)
{
    std::string base(stamp);
    if (!valid_world_id(base))
    {
        base = "world";
    }
    std::string id = base;
    for (int n = 2; taken(id); ++n)
    {
        id = std::format("{}-{}", base, n);
    }
    return id;
}

void add_names(std::vector<std::string>& list, const std::vector<std::string>& names)
{
    for (const auto& name : names)
    {
        if (!name.empty() && std::find(list.begin(), list.end(), name) == list.end())
        {
            list.push_back(name);
        }
    }
}

std::string level_for_suffix(std::string_view suffix)
{
    return suffix == "DM" || suffix == "dm" ? std::string("DemoMapka") : std::string();
}

std::string short_level(std::string_view level)
{
    const auto slash = level.find_last_of('/');
    if (slash != std::string_view::npos)
    {
        level.remove_prefix(slash + 1);
    }
    return std::string(level.substr(0, level.find('.')));
}

std::string money_text(std::int64_t dollars)
{
    const bool negative = dollars < 0;
    std::string digits = std::to_string(negative ? -dollars : dollars);
    for (auto at = static_cast<std::ptrdiff_t>(digits.size()) - 3; at > 0; at -= 3)
    {
        digits.insert(static_cast<std::size_t>(at), ",");
    }
    return (negative ? "-$" : "$") + digits;
}

std::string names_text(const std::vector<std::string>& names)
{
    constexpr std::size_t k_all = 4;   // up to this many are all named
    constexpr std::size_t k_shown = 3; // past it, this many are
    const std::size_t named = names.size() > k_all ? k_shown : names.size();
    std::vector<std::string> parts(names.begin(), names.begin() + static_cast<std::ptrdiff_t>(named));
    if (named < names.size())
    {
        parts.push_back(std::format("{} more", names.size() - named));
    }
    std::string out;
    for (std::size_t i = 0; i < parts.size(); ++i)
    {
        if (i > 0)
        {
            out += i + 1 == parts.size() ? " and " : ", ";
        }
        out += parts[i];
    }
    return out;
}

std::string ago_text(std::int64_t seconds)
{
    constexpr std::int64_t k_minute = 60;
    constexpr std::int64_t k_hour = 60 * k_minute;
    constexpr std::int64_t k_day = 24 * k_hour;
    if (seconds < k_minute)
    {
        return "just now";
    }
    if (seconds < k_hour)
    {
        return plural(seconds / k_minute, "minute") + " ago";
    }
    if (seconds < k_day)
    {
        return plural(seconds / k_hour, "hour") + " ago";
    }
    if (seconds < 2 * k_day)
    {
        return "yesterday";
    }
    return plural(seconds / k_day, "day") + " ago";
}

std::string map_text(std::string_view map)
{
    const std::string level = short_level(map);
    return level == "DemoMapka" ? std::string("base map") : level;
}

std::string date_text(std::int64_t ticks)
{
    // FDateTime counts from 1 January of year 1; 719162 days lie between that and 1970.
    constexpr std::int64_t k_ticks_per_second = 10'000'000;
    constexpr std::int64_t k_days_to_1970 = 719162;
    constexpr std::int64_t k_max_ticks = 3'155'378'975'999'999'999; // FDateTime's own limit, year 9999
    if (ticks <= 0 || ticks > k_max_ticks)
    {
        return {};
    }
    const std::int64_t seconds = ticks / k_ticks_per_second;
    const std::int64_t days = seconds / 86400 - k_days_to_1970;
    const std::int64_t in_day = seconds % 86400;
    const std::chrono::year_month_day date{std::chrono::sys_days{std::chrono::days{days}}};
    return std::format("{} {} {:02}:{:02}", static_cast<unsigned>(date.day()),
                       k_month[static_cast<unsigned>(date.month()) - 1], in_day / 3600, in_day / 60 % 60);
}

std::string world_detail(const WorldMeta& meta, bool has_save, std::int64_t now)
{
    std::string out = has_save ? std::string() : std::string("Not saved yet. ");
    const std::string state = state_text(meta, true);
    if (!state.empty())
    {
        out += capitalized(state) + ". ";
    }
    if (meta.last_played > 0)
    {
        const std::string when = ago_text(now - meta.last_played);
        out += meta.last_players.empty() ? std::format("Played {}.", when)
                                         : std::format("Played by {} {}.", names_text(meta.last_players), when);
    }
    return std::string(trim(out));
}

std::string world_log_text(const WorldMeta& meta)
{
    std::string details = state_text(meta, false);
    if (!meta.last_players.empty())
    {
        details += (details.empty() ? "" : ", ") + std::string("last played by ") + names_text(meta.last_players);
    }
    return details.empty() ? std::format("'{}'", meta.name) : std::format("'{}' ({})", meta.name, details);
}

} // namespace gsscoop::core
