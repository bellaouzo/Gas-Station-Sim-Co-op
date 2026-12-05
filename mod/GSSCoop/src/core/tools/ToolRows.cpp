#include "ToolRows.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <utility>

namespace gsscoop::core
{
namespace
{

char lower(char c)
{
    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
}

bool alnum(char c)
{
    return std::isalnum(static_cast<unsigned char>(c)) != 0;
}

std::string lowered(std::string_view text)
{
    std::string out(text);
    std::transform(out.begin(), out.end(), out.begin(), lower);
    return out;
}

std::vector<std::string> words(std::string_view text)
{
    std::vector<std::string> out;
    std::string word;
    for (const char c : text)
    {
        if (alnum(c) || c == '$')
        {
            word += lower(c);
        }
        else if (!word.empty())
        {
            out.push_back(std::exchange(word, {}));
        }
    }
    if (!word.empty())
    {
        out.push_back(word);
    }
    return out;
}

std::string initials(std::string_view text)
{
    std::string out;
    for (const auto& word : words(text))
    {
        out += word.front();
    }
    return out;
}

bool word_start(const std::string& text, std::size_t at)
{
    return at == 0 || !alnum(text[at - 1]);
}

// How well one query word matches a text: 0 none, higher is better.
int part_score(const std::string& text, const std::string& word, int prefix, int start, int inside)
{
    int best = 0;
    for (auto at = text.find(word); at != std::string::npos; at = text.find(word, at + 1))
    {
        best = std::max(best, at == 0 ? prefix : word_start(text, at) ? start : inside);
    }
    return best;
}

} // namespace

const char* category_name(ToolCategory category)
{
    switch (category)
    {
    case ToolCategory::Money:
        return "Money & stats";
    case ToolCategory::Items:
        return "Items";
    case ToolCategory::Upgrades:
        return "Upgrades";
    case ToolCategory::Unlocks:
        return "Unlocks";
    case ToolCategory::Fuel:
        return "Fuel";
    case ToolCategory::Customers:
        return "Customers & events";
    case ToolCategory::Maintenance:
        return "Dirt & wear";
    case ToolCategory::World:
        return "World & time";
    case ToolCategory::Players:
        return "Players";
    case ToolCategory::Saves:
        return "Saves";
    }
    return "";
}

int match_score(const ToolRow& row, std::string_view query)
{
    const auto parts = words(query);
    if (parts.empty())
    {
        return 0;
    }
    const std::string name = lowered(row.name);
    const std::string meta = lowered(row.meta);
    const std::string name_initials = initials(row.name);
    int total = 0;
    for (const auto& word : parts)
    {
        int best = part_score(name, word, 100, 80, 40);
        if (word.size() > 1 && name_initials.starts_with(word))
        {
            best = std::max(best, 60);
        }
        best = std::max(best, part_score(meta, word, 30, 30, 15));
        if (best == 0)
        {
            return 0;
        }
        total += best;
    }
    // a whole-name match beats a longer name with the same start
    if (lowered(query) == name)
    {
        total += 50;
    }
    return total;
}

std::vector<std::size_t> search_rows(const std::vector<ToolRow>& rows, std::string_view query,
                                     std::optional<ToolCategory> category)
{
    std::vector<std::size_t> out;
    if (words(query).empty())
    {
        for (std::size_t i = 0; i < rows.size(); ++i)
        {
            if (!category || rows[i].category == *category)
            {
                out.push_back(i);
            }
        }
        return out;
    }
    std::vector<std::pair<int, std::size_t>> scored;
    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        if (const int score = match_score(rows[i], query); score > 0)
        {
            scored.emplace_back(score, i);
        }
    }
    std::stable_sort(scored.begin(), scored.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    for (const auto& [score, index] : scored)
    {
        out.push_back(index);
    }
    return out;
}

std::string grouped(double value)
{
    const bool negative = value < 0;
    auto whole = static_cast<long long>(std::llround(negative ? -value : value));
    std::string digits = std::to_string(whole);
    std::string out;
    for (std::size_t i = 0; i < digits.size(); ++i)
    {
        if (i > 0 && (digits.size() - i) % 3 == 0)
        {
            out += ',';
        }
        out += digits[i];
    }
    return negative && whole != 0 ? "-" + out : out;
}

std::string pretty_name(std::string_view raw)
{
    std::string_view s = raw;
    for (const std::string_view suffix : {"_C", "_BP"})
    {
        if (s.ends_with(suffix))
        {
            s.remove_suffix(suffix.size());
        }
    }
    if (s.starts_with("BP_"))
    {
        s.remove_prefix(3);
    }
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i)
    {
        const char c = s[i];
        const bool camel =
            i > 0 && std::isupper(static_cast<unsigned char>(c)) && std::islower(static_cast<unsigned char>(s[i - 1]));
        if (c == '_' || c == ' ' || camel)
        {
            if (!out.empty() && out.back() != ' ')
            {
                out += ' ';
            }
            if (!camel)
            {
                continue;
            }
        }
        out += c;
    }
    while (!out.empty() && out.back() == ' ')
    {
        out.pop_back();
    }
    return out;
}

} // namespace gsscoop::core
