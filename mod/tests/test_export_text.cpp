#include "Check.h"
#include "core/ExportText.h"

#include <string>

using namespace gsscoop::core;

TEST(export_text_reads_structs_maps_and_text_atoms)
{
    const std::string text =
        "(Day=3,Info=((PRODUCTS, (Value=1.500000,Name=NSLOCTEXT(\"Ns\", \"Key\", \"Chips, salted\"))),"
        "(GAS, ())),Items=((A=1),(A=2)),Note=\"say \\\"hi\\\"\")";
    const auto node = parse_export_text(text);
    CHECK(node.has_value());
    if (!node)
    {
        return;
    }
    CHECK(node->is_struct());
    CHECK(node->field("Day") && node->field("Day")->atom == "3");
    const TextNode* info = node->field("Info");
    CHECK(info && info->group && !info->is_struct() && info->items.size() == 2);
    if (info && info->items.size() == 2)
    {
        const TextNode& pair = info->items[0];
        CHECK(pair.is_pair() && pair.items[0].atom == "PRODUCTS");
        const TextNode* name = pair.items[1].field("Name");
        CHECK(name && name->atom == "NSLOCTEXT(\"Ns\", \"Key\", \"Chips, salted\")");
        CHECK(info->items[1].is_pair() && info->items[1].items[1].group && info->items[1].items[1].items.empty());
    }
    CHECK(node->field("Note") && node->field("Note")->atom == "\"say \\\"hi\\\"\"");
    CHECK(node->field("Items") && node->field("Items")->items.size() == 2);
}

TEST(export_text_writes_what_it_read)
{
    const std::string text = "(A=1,B=((K, (V=2.000000))),C=(),D=INVTEXT(\"x\"))";
    const auto node = parse_export_text(text);
    CHECK(node && write_export_text(*node) == "(A=1,B=((K,(V=2.000000))),C=(),D=INVTEXT(\"x\"))");
    const auto again = node ? parse_export_text(write_export_text(*node)) : std::nullopt;
    CHECK(again && write_export_text(*again) == write_export_text(*node));
}

TEST(export_text_rejects_broken_text)
{
    CHECK(!parse_export_text("(A=1"));
    CHECK(!parse_export_text("((A=1)"));
    CHECK(!parse_export_text("(A=\"open)"));
    CHECK(!parse_export_text("(A=1)x"));
    CHECK(!parse_export_text("(A=NSLOCTEXT(\"a\")"));
    std::string deep(k_max_text_depth + 1, '(');
    deep += std::string(k_max_text_depth + 1, ')');
    CHECK(!parse_export_text(deep));
    std::string fits(k_max_text_depth, '(');
    fits += std::string(k_max_text_depth, ')');
    CHECK(parse_export_text(fits).has_value());
    CHECK(parse_export_text("  ( A = 1 , B = 2 )  ").has_value());
}

TEST(export_text_survives_every_cut_and_stray_byte)
{
    const std::string text =
        "(Day=3,Info=((PRODUCTS, (Value=1.500000,Name=NSLOCTEXT(\"Ns\", \"K\", \"a, \\\"b\\\"\")))))";
    CHECK(parse_export_text(text).has_value());
    int read = 0;
    for (std::size_t n = 0; n < text.size(); ++n)
    {
        read += parse_export_text(text.substr(0, n)).has_value() ? 1 : 0;
        std::string stray = text;
        stray[n] = static_cast<char>("(),=\"\\"[n % 6]);
        if (const auto node = parse_export_text(stray))
        {
            CHECK(parse_export_text(write_export_text(*node)).has_value());
        }
    }
    CHECK(read <= 1); // only the empty text, read as an empty atom
}
