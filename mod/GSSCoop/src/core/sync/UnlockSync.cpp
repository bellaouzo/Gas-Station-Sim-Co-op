#include "UnlockSync.h"

#include <algorithm>
#include <utility>

namespace gsscoop::core
{

bool synced_unlock_tag(std::string_view tag)
{
    return !tag.empty() && tag != "None" && !tag.starts_with("UI.RedDots");
}

std::vector<UnlockTag> normalize_unlocks(std::vector<UnlockTag> tags)
{
    std::erase_if(tags, [](const UnlockTag& t) { return !synced_unlock_tag(t.tag); });
    std::stable_sort(tags.begin(), tags.end(), [](const UnlockTag& a, const UnlockTag& b) { return a.tag < b.tag; });
    const auto last =
        std::unique(tags.begin(), tags.end(), [](const UnlockTag& a, const UnlockTag& b) { return a.tag == b.tag; });
    tags.erase(last, tags.end());
    if (tags.size() > k_max_unlock_tags)
    {
        tags.resize(k_max_unlock_tags);
    }
    return tags;
}

std::vector<UnlockTag> unlock_changes(std::span<const UnlockTag> host, std::span<const UnlockTag> local)
{
    std::vector<UnlockTag> out;
    for (const UnlockTag& h : host)
    {
        const auto it = std::lower_bound(local.begin(), local.end(), h.tag,
                                         [](const UnlockTag& t, const std::string& tag) { return t.tag < tag; });
        if (it == local.end() || it->tag != h.tag || it->state != h.state)
        {
            out.push_back(h);
        }
    }
    return out;
}

bool UnlockBroadcast::same(const UnlockTagsMsg& now) const
{
    return m_last && m_last->gameplay == now.gameplay && m_last->ui == now.ui;
}

bool UnlockBroadcast::changed(const UnlockTagsMsg& now)
{
    if (same(now))
    {
        return false;
    }
    m_last = now;
    return true;
}

} // namespace gsscoop::core
