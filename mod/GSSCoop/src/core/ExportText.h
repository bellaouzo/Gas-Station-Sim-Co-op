#pragma once
// Unreal export text (what ExportTextItem writes and ImportText reads) as a tree: a struct is a group of
// Name=value items, an array a group of values and a map a group of (key, value) pairs. Anything else,
// quoted strings and NSLOCTEXT(...) included, is kept as raw text.
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::core
{

struct TextNode
{
    std::string name; // set for a struct field
    std::string atom; // the value when it isn't a group
    std::vector<TextNode> items;
    bool group{};

    // every item has a name
    bool is_struct() const;
    // two unnamed items, the first not a group
    bool is_pair() const;
    TextNode* field(std::string_view field_name);
    const TextNode* field(std::string_view field_name) const;
};

inline constexpr int k_max_text_depth = 32;

// nullopt for unbalanced brackets or quotes, nesting deeper than k_max_text_depth, or text after the value
std::optional<TextNode> parse_export_text(std::string_view text);
std::string write_export_text(const TextNode& node);

} // namespace gsscoop::core
