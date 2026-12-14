#pragma once
// A small JSON reader (RFC 8259) for the GitHub releases list. Numbers keep their text.
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gsscoop::core
{

struct JsonValue
{
    enum class Kind
    {
        Null,
        Bool,
        Number,
        String,
        Array,
        Object,
    };

    Kind kind{Kind::Null};
    bool boolean{};
    std::string text; // a String's value, or a Number as written
    std::vector<JsonValue> items;
    std::vector<std::pair<std::string, JsonValue>> members;

    // A member of an object; nullptr if there is none or this is not an object.
    const JsonValue* find(std::string_view key) const;
    // The member's string, or empty.
    std::string string_at(std::string_view key) const;
    bool bool_at(std::string_view key) const;
    // The member as a whole number of at least 0, or nullopt.
    std::optional<std::uint64_t> count_at(std::string_view key) const;
};

// nullopt for anything that isn't a single JSON value, or nests deeper than max_depth.
std::optional<JsonValue> parse_json(std::string_view text, std::size_t max_depth = 64);

} // namespace gsscoop::core
