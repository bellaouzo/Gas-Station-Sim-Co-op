#include "BodyAnimPick.h"

#include <utility>

namespace gsscoop::core
{

BodyAnimPick::BodyAnimPick(std::span<const BodyAnim> anims, std::string skeleton)
    : m_anims(anims), m_skeleton(std::move(skeleton))
{
}

const BodyAnim* BodyAnimPick::next() const
{
    if (m_chosen >= 0 || m_skeleton.empty() || m_seen.size() >= m_anims.size())
    {
        return nullptr;
    }
    return &m_anims[m_seen.size()];
}

void BodyAnimPick::checked(std::string_view anim_skeleton)
{
    if (!next())
    {
        return;
    }
    if (!anim_skeleton.empty() && anim_skeleton == m_skeleton)
    {
        m_chosen = static_cast<int>(m_seen.size());
    }
    m_seen.emplace_back(anim_skeleton);
}

const BodyAnim* BodyAnimPick::chosen() const
{
    return m_chosen >= 0 ? &m_anims[m_chosen] : nullptr;
}

std::string BodyAnimPick::why_none() const
{
    if (m_anims.empty())
    {
        return "the tool has no body animation";
    }
    if (m_skeleton.empty())
    {
        return "the body has no skeleton yet";
    }
    std::string out;
    for (std::size_t i = 0; i < m_seen.size(); ++i)
    {
        out += i ? "; " : "";
        out += std::string(short_asset_name(m_anims[i].anim));
        out += m_seen[i].empty() ? " didn't load" : " is for '" + std::string(short_asset_name(m_seen[i])) + "'";
    }
    return out;
}

std::string_view short_asset_name(std::string_view path)
{
    const auto cut = path.find_last_of("./");
    return cut == std::string_view::npos ? path : path.substr(cut + 1);
}

} // namespace gsscoop::core
