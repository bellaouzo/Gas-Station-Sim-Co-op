#include "LevelSet.h"

#include "core/Hash.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <format>
#include <initializer_list>

namespace gsscoop::core
{
namespace
{

// Listed in docs/systems/world.md, "Level inventory": the story and cinematics group that isn't a quest
// zone or a sequencer by name.
constexpr std::string_view k_local_levels[] = {"prologue_basketball_destroyed", "upgradelevel"};

constexpr std::size_t k_names_logged = 20;

std::string lower(std::string_view text)
{
    std::string out(text);
    std::transform(out.begin(), out.end(), out.begin(),
                   [](char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); });
    return out;
}

bool ends_with(std::string_view text, std::string_view tail)
{
    return text.size() >= tail.size() && text.substr(text.size() - tail.size()) == tail;
}

bool name_less(const std::string& a, const std::string& b)
{
    return lower(a) < lower(b);
}

std::string name_list(const std::vector<std::string>& names)
{
    std::string out;
    for (std::size_t i = 0; i < names.size() && i < k_names_logged; ++i)
    {
        out += (i ? ", " : "") + names[i];
    }
    if (names.size() > k_names_logged)
    {
        out += std::format(" and {} more", names.size() - k_names_logged);
    }
    return out;
}

} // namespace

bool counts_in_level_set(std::string_view package)
{
    const std::string path = lower(package);
    if (!path.starts_with("/game/") || path.starts_with("/game/sequencers/"))
    {
        return false;
    }
    const std::string name = lower(short_level_name(path));
    if (name.empty() || name.find("quest") != std::string::npos || ends_with(name, "_sequencer") ||
        ends_with(name, "_seq"))
    {
        return false;
    }
    return std::find(std::begin(k_local_levels), std::end(k_local_levels), name) == std::end(k_local_levels);
}

std::vector<LevelShown> level_set(const std::vector<LevelReading>& readings)
{
    std::vector<LevelShown> out;
    for (const auto& r : readings)
    {
        if (r.state.loaded && counts_in_level_set(r.package))
        {
            out.push_back(LevelShown{short_level_name(r.package), r.state.visible});
        }
    }
    std::stable_sort(out.begin(), out.end(),
                     [](const LevelShown& a, const LevelShown& b) { return name_less(a.level, b.level); });
    out.erase(std::unique(out.begin(), out.end(),
                          [](const LevelShown& a, const LevelShown& b) { return same_level(a.level, b.level); }),
              out.end());
    return out;
}

std::uint32_t digest_levels(const std::vector<LevelShown>& set)
{
    Fnv1a hash;
    for (const auto& l : set)
    {
        const std::string name = lower(l.level);
        hash.add_int(static_cast<std::uint32_t>(name.size())).add(name).add_int(std::uint8_t{l.visible});
    }
    return hash.value32();
}

LevelDiff diff_levels(const std::vector<LevelShown>& host, const std::vector<LevelShown>& local)
{
    LevelDiff out;
    std::size_t h = 0;
    std::size_t l = 0;
    while (h < host.size() || l < local.size())
    {
        if (l == local.size() || (h < host.size() && name_less(host[h].level, local[l].level)))
        {
            out.host_only.push_back(host[h++]);
        }
        else if (h == host.size() || name_less(local[l].level, host[h].level))
        {
            out.local_only.push_back(local[l++].level);
        }
        else
        {
            if (host[h].visible != local[l].visible)
            {
                out.shown.push_back(host[h]);
            }
            ++h;
            ++l;
        }
    }
    return out;
}

std::string describe(const LevelDiff& diff)
{
    std::vector<std::string> host_only;
    for (const auto& l : diff.host_only)
    {
        host_only.push_back(l.level);
    }
    std::vector<std::string> shown_on_host;
    std::vector<std::string> shown_here;
    for (const auto& l : diff.shown)
    {
        (l.visible ? shown_on_host : shown_here).push_back(l.level);
    }
    std::string out;
    const auto add = [&out](const char* what, const std::vector<std::string>& names) {
        if (!names.empty())
        {
            out += std::format("{}{}: {}", out.empty() ? "" : "; ", what, name_list(names));
        }
    };
    add("loaded only on the host", host_only);
    add("loaded only here", diff.local_only);
    add("shown on the host but hidden here", shown_on_host);
    add("hidden on the host but shown here", shown_here);
    return out;
}

std::vector<LevelStateMsg> level_fixes(const LevelDiff& diff)
{
    std::vector<LevelStateMsg> out;
    for (const auto& name : diff.local_only)
    {
        out.push_back(LevelStateMsg{name, false, false});
    }
    for (const auto* list : {&diff.host_only, &diff.shown})
    {
        for (const auto& l : *list)
        {
            out.push_back(LevelStateMsg{l.level, true, l.visible});
        }
    }
    return out;
}

} // namespace gsscoop::core
