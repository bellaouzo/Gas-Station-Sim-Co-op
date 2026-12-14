#include "ChatSync.h"

#include <algorithm>

namespace gsscoop::core
{
namespace
{

bool continuation(unsigned char c)
{
    return (c & 0xC0) == 0x80;
}

// The length of the UTF-8 sequence at text[i] and its code point; 0 for a broken one. Overlong forms and
// surrogates count as broken.
std::size_t decode_at(std::string_view text, std::size_t i, char32_t& cp)
{
    const auto byte = [&](std::size_t k) { return static_cast<unsigned char>(text[i + k]); };
    const unsigned char b0 = byte(0);
    const std::size_t left = text.size() - i;
    if (b0 < 0x80)
    {
        cp = b0;
        return 1;
    }
    if (b0 >= 0xC2 && b0 <= 0xDF && left >= 2 && continuation(byte(1)))
    {
        cp = (char32_t{b0} & 0x1F) << 6 | (byte(1) & 0x3F);
        return 2;
    }
    if (b0 >= 0xE0 && b0 <= 0xEF && left >= 3 && continuation(byte(1)) && continuation(byte(2)))
    {
        cp = (char32_t{b0} & 0x0F) << 12 | char32_t(byte(1) & 0x3F) << 6 | (byte(2) & 0x3F);
        const bool overlong = cp < 0x800;
        const bool surrogate = cp >= 0xD800 && cp <= 0xDFFF;
        return overlong || surrogate ? 0 : 3;
    }
    if (b0 >= 0xF0 && b0 <= 0xF4 && left >= 4 && continuation(byte(1)) && continuation(byte(2)) &&
        continuation(byte(3)))
    {
        cp = (char32_t{b0} & 0x07) << 18 | char32_t(byte(1) & 0x3F) << 12 | char32_t(byte(2) & 0x3F) << 6 |
             (byte(3) & 0x3F);
        return cp < 0x10000 || cp > 0x10FFFF ? 0 : 4;
    }
    return 0;
}

// Control characters, line breaks and the marks that turn text around; they become spaces.
bool unwanted(char32_t cp)
{
    return cp < 0x20 || (cp >= 0x7F && cp <= 0x9F) || cp == 0x200E || cp == 0x200F || cp == 0x2028 || cp == 0x2029 ||
           (cp >= 0x202A && cp <= 0x202E) || (cp >= 0x2066 && cp <= 0x2069);
}

} // namespace

std::string clean_chat_text(std::string_view text)
{
    std::string out;
    bool space = false; // a space is owed before the next character
    std::size_t i = 0;
    while (i < text.size())
    {
        char32_t cp = 0;
        const std::size_t len = decode_at(text, i, cp);
        std::string_view piece = len ? text.substr(i, len) : std::string_view("?");
        i += len ? len : 1;
        if (len && (cp == ' ' || unwanted(cp)))
        {
            space = !out.empty();
            continue;
        }
        const std::size_t need = piece.size() + (space ? 1 : 0);
        if (out.size() + need > k_max_chat_bytes)
        {
            break;
        }
        if (std::exchange(space, false))
        {
            out += ' ';
        }
        out += piece;
    }
    return out;
}

bool ChatRateLimit::allow(PlayerId id, double now)
{
    Bucket& b = m_buckets.try_emplace(id, Bucket{k_burst, now}).first->second;
    b.tokens = std::min(k_burst, b.tokens + std::max(0.0, now - b.at) / k_refill_seconds);
    b.at = now;
    if (b.tokens < 1.0)
    {
        return false;
    }
    b.tokens -= 1.0;
    return true;
}

void ChatLog::add(ChatLine line)
{
    m_lines.push_back(std::move(line));
    while (m_lines.size() > k_capacity)
    {
        m_lines.pop_front();
    }
}

std::vector<ChatLineView> ChatLog::visible(double now, bool open) const
{
    std::vector<ChatLineView> out;
    const std::size_t most = open ? k_open_lines : k_closed_lines;
    for (auto it = m_lines.rbegin(); it != m_lines.rend() && out.size() < most; ++it)
    {
        float alpha = 1.f;
        if (!open)
        {
            const double left = k_show_seconds - std::max(0.0, now - it->at);
            if (left <= 0.0)
            {
                break;
            }
            alpha = static_cast<float>(std::clamp(left / k_fade_seconds, 0.0, 1.0));
        }
        out.push_back({it->sender, it->name, it->text, alpha});
    }
    std::reverse(out.begin(), out.end());
    return out;
}

std::vector<ChatRoster::Change> ChatRoster::update(const std::vector<std::pair<PlayerId, std::string>>& players)
{
    std::map<PlayerId, std::string> current(players.begin(), players.end());
    std::vector<Change> changes;
    if (!m_seen)
    {
        m_seen = !current.empty();
        m_players = std::move(current);
        return changes;
    }
    for (const auto& [id, name] : m_players)
    {
        if (!current.contains(id))
        {
            changes.push_back({id, name, false});
        }
    }
    for (const auto& [id, name] : current)
    {
        if (!m_players.contains(id))
        {
            changes.push_back({id, name, true});
        }
    }
    m_players = std::move(current);
    return changes;
}

void ChatRoster::clear()
{
    m_players.clear();
    m_seen = false;
}

} // namespace gsscoop::core
