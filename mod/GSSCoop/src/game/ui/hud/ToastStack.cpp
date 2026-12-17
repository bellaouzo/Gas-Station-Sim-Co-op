#include "ToastStack.h"

#include "HudCanvas.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace gsscoop::game
{
namespace
{

constexpr float k_text_px = 16.f;
constexpr float k_max_text_w = 600.f;
constexpr float k_pad = 16.f;
constexpr float k_one_line_h = 36.f;
constexpr float k_two_line_h = 56.f;
constexpr float k_line_h = 19.f;
constexpr float k_spacing = 6.f;
constexpr double k_enter_seconds = 0.2;
constexpr float k_reflow_rate = 14.f;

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

} // namespace

// Word-wrapped to two lines at most; the second ends in "..." when the text doesn't fit.
const std::vector<std::string>& ToastStack::lines(HudCanvas& canvas, const std::string& text)
{
    if (const auto it = m_lines.find(text); it != m_lines.end())
    {
        return it->second;
    }
    std::vector<std::string> out{""};
    bool cut = false;
    for (const auto& word : words_of(text))
    {
        const std::string joined = out.back().empty() ? word : out.back() + " " + word;
        if (out.back().empty() || canvas.measure(joined, k_text_px).w <= k_max_text_w)
        {
            out.back() = joined;
        }
        else if (out.size() < 2)
        {
            out.push_back(word);
        }
        else
        {
            cut = true;
            break;
        }
    }
    std::string& last = out.back();
    if (cut || canvas.measure(last, k_text_px).w > k_max_text_w)
    {
        while (!last.empty() && canvas.measure(last + "...", k_text_px).w > k_max_text_w)
        {
            last.pop_back();
        }
        last += "...";
    }
    return m_lines.insert_or_assign(text, std::move(out)).first->second;
}

void ToastStack::draw(HudCanvas& canvas, const std::vector<core::ToastView>& toasts, float top, float screen_w,
                      double dt)
{
    std::set<std::string> shown;
    float slot = top;
    for (const auto& toast : toasts)
    {
        shown.insert(toast.text);
        const auto& text_lines = lines(canvas, toast.text);
        float text_w = 0;
        for (const auto& line : text_lines)
        {
            text_w = std::max(text_w, canvas.measure(line, k_text_px).w);
        }
        const float w = k_pad + text_w + k_pad;
        const float h = text_lines.size() > 1 ? k_two_line_h : k_one_line_h;

        float& y = m_y.try_emplace(toast.text, slot).first->second;
        y += (slot - y) * std::min(1.f, static_cast<float>(dt) * k_reflow_rate);
        slot += h + k_spacing;

        const float enter = ease_out_cubic(static_cast<float>(toast.age / k_enter_seconds));
        const double remaining = toast.lifetime - toast.age;
        const float exit =
            toast.fade_out > 0 ? static_cast<float>(std::clamp(remaining / toast.fade_out, 0.0, 1.0)) : 1.f;
        const float alpha = enter * exit;
        const float x = std::round((screen_w - w) / 2);
        const float top_y = std::round(y - 8 * (1 - enter));
        const Color accent = toast_color(toast.kind);

        canvas.rect(x, top_y, w, h, faded(k_panel, alpha));
        canvas.rect(x, top_y, 3, h, faded(accent, alpha));
        if (text_lines.size() == 1)
        {
            canvas.text_in_row(text_lines[0], x + k_pad, top_y, h, faded(k_text, alpha), k_text_px);
        }
        else
        {
            for (std::size_t i = 0; i < text_lines.size(); ++i)
            {
                canvas.text_in_row(text_lines[i], x + k_pad, top_y + 9 + static_cast<float>(i) * k_line_h, k_line_h,
                                   faded(k_text, alpha), k_text_px);
            }
        }
        const auto left = static_cast<float>(std::clamp(remaining / toast.lifetime, 0.0, 1.0));
        canvas.rect(x + 3, top_y + h - 2, (w - 3) * left, 2, faded(accent, alpha * 0.55f));
    }
    std::erase_if(m_y, [&](const auto& entry) { return !shown.contains(entry.first); });
    std::erase_if(m_lines, [&](const auto& entry) { return !shown.contains(entry.first); });
}

} // namespace gsscoop::game
