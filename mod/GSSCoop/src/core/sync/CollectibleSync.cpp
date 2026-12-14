#include "CollectibleSync.h"

#include "core/Bytes.h"
#include "core/protocol/Fields.h"

namespace gsscoop::core
{
namespace
{

constexpr std::string_view k_card_prefixes[] = {"CollectibleCard_BP_", "Base_CollectibleCard_BP"};

} // namespace

Bytes encode_take(const CollectibleTake& take)
{
    ByteWriter w;
    write(w, take);
    return w.take();
}

std::optional<CollectibleTake> decode_take(std::span<const std::uint8_t> data)
{
    ByteReader r(data);
    CollectibleTake take;
    if (!read(r, take) || !r.ok() || !r.at_end())
    {
        return std::nullopt;
    }
    return take;
}

const char* card_refusal_text(CardRefusal why)
{
    switch (why)
    {
    case CardRefusal::None:
        return "no reason given";
    case CardRefusal::Taken:
        return "someone picked it up first";
    case CardRefusal::NotACard:
        return "it isn't a card in the host's world";
    }
    return "unknown reason";
}

Bytes encode_card_refusal(CardRefusal why)
{
    ByteWriter w;
    w.u8(static_cast<std::uint8_t>(why));
    return w.take();
}

CardRefusal decode_card_refusal(std::span<const std::uint8_t> data)
{
    ByteReader r(data);
    const std::uint8_t why = r.u8();
    if (!r.ok() || why > static_cast<std::uint8_t>(CardRefusal::NotACard))
    {
        return CardRefusal::None;
    }
    return static_cast<CardRefusal>(why);
}

std::string join_soft_path(std::string_view asset, std::string_view sub)
{
    std::string out(asset);
    if (!sub.empty())
    {
        out += ':';
        out += sub;
    }
    return out;
}

std::pair<std::string, std::string> split_soft_path(std::string_view path)
{
    const auto colon = path.find(':');
    if (colon == std::string_view::npos)
    {
        return {std::string(path), {}};
    }
    return {std::string(path.substr(0, colon)), std::string(path.substr(colon + 1))};
}

bool is_card_path(std::string_view path)
{
    const auto [asset, sub] = split_soft_path(path);
    if (asset.empty() || asset.front() != '/' || !sub.starts_with("PersistentLevel."))
    {
        return false;
    }
    const std::string_view name = std::string_view(sub).substr(sub.rfind('.') + 1);
    for (std::string_view prefix : k_card_prefixes)
    {
        if (name.size() > prefix.size() && name.starts_with(prefix))
        {
            return true;
        }
    }
    return false;
}

bool CollectibleSync::take(const std::string& card)
{
    if (card.empty() || card.size() > k_max_card_path || m_taken.size() >= k_max_taken_cards ||
        !m_paths.insert(card).second)
    {
        return false;
    }
    m_taken.push_back(card);
    return true;
}

std::vector<std::string> CollectibleSync::add_all(const std::vector<std::string>& list)
{
    std::vector<std::string> fresh;
    for (const std::string& card : list)
    {
        if (take(card))
        {
            fresh.push_back(card);
        }
    }
    return fresh;
}

bool CollectibleSync::ask(const std::string& card, double now)
{
    if (card.empty() || is_taken(card) || asking(card, now))
    {
        return false;
    }
    m_asks[card] = now;
    return true;
}

bool CollectibleSync::asking(const std::string& card, double now) const
{
    const auto it = m_asks.find(card);
    return it != m_asks.end() && now - it->second < k_ask_timeout;
}

void CollectibleSync::reset()
{
    m_taken.clear();
    m_paths.clear();
    m_asks.clear();
}

} // namespace gsscoop::core
