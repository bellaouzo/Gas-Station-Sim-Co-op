#include "ChatPanel.h"

#include "HudCanvas.h"

#include <algorithm>
#include <cstddef>
#include <set>

namespace gsscoop::game
{
namespace
{

constexpr float k_text_px = 16.f;
constexpr float k_row_h = 21.f;
constexpr float k_pad_x = 10.f;
constexpr float k_pad_y = 4.f;
constexpr float k_gap = 3.f;        // between lines, and above the box
constexpr float k_top_share = 0.3f; // lines that would reach above this share of the screen are left out
constexpr float k_text_w = k_chat_width - 2 * k_pad_x;

std::vector<std::string> words_of(const std::string& text)
{
    std::vector<std::string> words;
    std::size_t start = 0;
    while (start < text.size())
    {
        const std::size_t end = std::min(text.find(' ', start), text.size());
        if (end > start)
        {
            words.push_back(text.substr(start, end - start));
        }
        start = end + 1;
    }
    return words;
}

// The start of the UTF-8 character that byte i is part of.
std::size_t char_start(const std::string& s, std::size_t i)
{
    while (i > 0 && i < s.size() && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80)
    {
        --i;
    }
    return i;
}

// How many bytes of word fit in width, cut between characters; at least one character.
std::size_t fitting(HudCanvas& canvas, const std::string& word, float width)
{
    const float full = canvas.measure(word, k_text_px).w;
    auto cut = static_cast<std::size_t>(static_cast<float>(word.size()) * width / std::max(full, 1.f));
    cut = char_start(word, std::min(cut, word.size()));
    while (cut > 0 && canvas.measure(word.substr(0, cut), k_text_px).w > width)
    {
        cut = char_start(word, cut - 1);
    }
    if (cut == 0)
    {
        cut = 1;
        while (cut < word.size() && (static_cast<unsigned char>(word[cut]) & 0xC0) == 0x80)
        {
            ++cut;
        }
    }
    return cut;
}

} // namespace

const std::vector<std::string>& ChatPanel::rows(HudCanvas& canvas, const core::ChatLineView& line, float name_w)
{
    const std::string key = line.name + '\n' + line.text;
    if (const auto it = m_rows.find(key); it != m_rows.end())
    {
        return it->second;
    }
    std::vector<std::string> out{""};
    const auto width = [&] { return out.size() == 1 ? std::max(k_text_w - name_w, 40.f) : k_text_w; };
    for (const auto& word : words_of(line.text))
    {
        const std::string joined = out.back().empty() ? word : out.back() + " " + word;
        if (canvas.measure(joined, k_text_px).w <= width())
        {
            out.back() = joined;
            continue;
        }
        if (!out.back().empty())
        {
            out.emplace_back();
        }
        std::string rest = word;
        while (canvas.measure(rest, k_text_px).w > width())
        {
            const std::size_t cut = fitting(canvas, rest, width());
            out.back() = rest.substr(0, cut);
            out.emplace_back();
            rest = rest.substr(cut);
        }
        out.back() = rest;
    }
    return m_rows[key] = std::move(out);
}

void ChatPanel::draw(HudCanvas& canvas, const OverlayFrame& frame, float screen_h)
{
    std::set<std::string> shown;
    float bottom = screen_h - k_chat_box_bottom - k_chat_box_height - k_gap;
    for (auto it = frame.chat.rbegin(); it != frame.chat.rend(); ++it)
    {
        const auto& line = *it;
        const bool notice = line.sender == core::k_no_player;
        const std::string name = notice ? std::string() : line.name + ": ";
        const float name_w = name.empty() ? 0.f : canvas.measure(name, k_text_px).w;
        const auto& text_rows = rows(canvas, line, name_w);
        shown.insert(line.name + '\n' + line.text);
        const float h = 2 * k_pad_y + static_cast<float>(text_rows.size()) * k_row_h;
        const float top = bottom - h;
        if (top < screen_h * k_top_share)
        {
            break;
        }
        const float a = line.alpha;
        float text_w = name_w;
        for (std::size_t i = 0; i < text_rows.size(); ++i)
        {
            text_w = std::max(text_w, (i == 0 ? name_w : 0.f) + canvas.measure(text_rows[i], k_text_px).w);
        }
        canvas.rect(k_chat_left, top, std::min(k_chat_width, text_w + 2 * k_pad_x), h, faded(k_panel_tag, a));
        if (!notice)
        {
            canvas.text_in_row(name, k_chat_left + k_pad_x, top + k_pad_y, k_row_h, faded(player_color(line.sender), a),
                               k_text_px);
        }
        const Color color = notice ? k_text_3 : k_text;
        for (std::size_t i = 0; i < text_rows.size(); ++i)
        {
            const float x = k_chat_left + k_pad_x + (i == 0 ? name_w : 0.f);
            canvas.text_in_row(text_rows[i], x, top + k_pad_y + static_cast<float>(i) * k_row_h, k_row_h,
                               faded(color, a), k_text_px);
        }
        bottom = top - k_gap;
    }
    std::erase_if(m_rows, [&](const auto& entry) { return !shown.contains(entry.first); });
}

} // namespace gsscoop::game
