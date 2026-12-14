#pragma once
// Finding code in the game's exe by its bytes, so a hook doesn't depend on one build's addresses.
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace gsscoop::core
{

struct BytePattern
{
    std::vector<std::uint8_t> bytes;
    std::vector<bool> known; // false where any byte matches
};

// Space-separated hex bytes, with ?? or ? for any byte: "40 56 48 81 EC ?? ?? ?? ??". Nullopt when a token
// isn't one of those, or when no byte is known.
std::optional<BytePattern> parse_pattern(std::string_view text);

// Offsets in data where the pattern matches, in order, at most max_hits of them.
std::vector<std::size_t> find_pattern(std::span<const std::uint8_t> data, const BytePattern& pattern,
                                      std::size_t max_hits);

} // namespace gsscoop::core
