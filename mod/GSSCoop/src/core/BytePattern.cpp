#include "BytePattern.h"

#include <algorithm>
#include <functional>

namespace gsscoop::core
{
namespace
{

int hex_digit(char c)
{
    if (c >= '0' && c <= '9')
    {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f')
    {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F')
    {
        return c - 'A' + 10;
    }
    return -1;
}

bool is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

struct Run
{
    std::size_t start{};
    std::size_t length{};
};

// The longest stretch of known bytes, searched for first; the rest is checked where it turns up.
Run longest_run(const BytePattern& pattern)
{
    Run best;
    Run current;
    for (std::size_t i = 0; i < pattern.known.size(); ++i)
    {
        if (!pattern.known[i])
        {
            current = Run{i + 1, 0};
            continue;
        }
        ++current.length;
        if (current.length > best.length)
        {
            best = current;
        }
    }
    return best;
}

bool matches_at(std::span<const std::uint8_t> data, std::size_t at, const BytePattern& pattern)
{
    for (std::size_t i = 0; i < pattern.bytes.size(); ++i)
    {
        if (pattern.known[i] && data[at + i] != pattern.bytes[i])
        {
            return false;
        }
    }
    return true;
}

} // namespace

std::optional<BytePattern> parse_pattern(std::string_view text)
{
    BytePattern pattern;
    std::size_t i = 0;
    while (i < text.size())
    {
        if (is_space(text[i]))
        {
            ++i;
            continue;
        }
        std::size_t end = i;
        while (end < text.size() && !is_space(text[end]))
        {
            ++end;
        }
        const std::string_view token = text.substr(i, end - i);
        i = end;
        if (token == "?" || token == "??")
        {
            pattern.bytes.push_back(0);
            pattern.known.push_back(false);
            continue;
        }
        if (token.size() != 2 || hex_digit(token[0]) < 0 || hex_digit(token[1]) < 0)
        {
            return std::nullopt;
        }
        pattern.bytes.push_back(static_cast<std::uint8_t>(hex_digit(token[0]) * 16 + hex_digit(token[1])));
        pattern.known.push_back(true);
    }
    if (std::find(pattern.known.begin(), pattern.known.end(), true) == pattern.known.end())
    {
        return std::nullopt;
    }
    return pattern;
}

std::vector<std::size_t> find_pattern(std::span<const std::uint8_t> data, const BytePattern& pattern,
                                      std::size_t max_hits)
{
    std::vector<std::size_t> hits;
    const std::size_t size = pattern.bytes.size();
    const Run run = longest_run(pattern);
    if (run.length == 0 || size > data.size() || pattern.known.size() != size)
    {
        return hits;
    }
    const auto anchor = pattern.bytes.begin() + static_cast<std::ptrdiff_t>(run.start);
    const std::boyer_moore_horspool_searcher searcher(anchor, anchor + static_cast<std::ptrdiff_t>(run.length));
    // The anchor can't start before run.start or after the last place a whole pattern fits.
    auto from = data.begin() + static_cast<std::ptrdiff_t>(run.start);
    const auto last = data.end() - static_cast<std::ptrdiff_t>(size - run.start - run.length);
    while (hits.size() < max_hits)
    {
        const auto found = searcher(from, last).first;
        if (found == last)
        {
            break;
        }
        const auto at = static_cast<std::size_t>(found - data.begin()) - run.start;
        if (matches_at(data, at, pattern))
        {
            hits.push_back(at);
        }
        from = found + 1;
    }
    return hits;
}

} // namespace gsscoop::core
