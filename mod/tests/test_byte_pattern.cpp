#include "Check.h"
#include "core/BytePattern.h"

#include <cstdint>
#include <vector>

using namespace gsscoop::core;

namespace
{

using Bytes = std::vector<std::uint8_t>;
using Hits = std::vector<std::size_t>;

Hits find(const Bytes& data, const char* text, std::size_t max_hits = 8)
{
    const auto pattern = parse_pattern(text);
    CHECK(pattern.has_value());
    return pattern ? find_pattern(data, *pattern, max_hits) : Hits{};
}

} // namespace

TEST(byte_pattern_parses_hex_and_wildcards)
{
    const auto p = parse_pattern("40 5a ?? Fe ?\t0f");
    CHECK(p.has_value());
    if (p)
    {
        CHECK_EQ(p->bytes.size(), std::size_t{6});
        CHECK_EQ(p->bytes[0], std::uint8_t{0x40});
        CHECK_EQ(p->bytes[1], std::uint8_t{0x5a});
        CHECK_EQ(p->bytes[3], std::uint8_t{0xfe});
        CHECK_EQ(p->bytes[5], std::uint8_t{0x0f});
        CHECK_EQ(p->known, (std::vector<bool>{true, true, false, true, false, true}));
    }
}

TEST(byte_pattern_rejects_bad_text)
{
    CHECK(!parse_pattern(""));
    CHECK(!parse_pattern("   "));
    CHECK(!parse_pattern("?? ??"));
    CHECK(!parse_pattern("4"));
    CHECK(!parse_pattern("405"));
    CHECK(!parse_pattern("4G"));
    CHECK(!parse_pattern("40 ???"));
    CHECK(!parse_pattern("0x40"));
    CHECK(!parse_pattern("40,56"));
}

TEST(byte_pattern_finds_at_start_middle_and_end)
{
    const Bytes data{0x40, 0x56, 0x00, 0x11, 0x40, 0x56, 0x22, 0x40, 0x56};
    CHECK_EQ(find(data, "40 56"), (Hits{0, 4, 7}));
    CHECK_EQ(find(data, "56 22 40"), (Hits{5}));
    CHECK_EQ(find(data, "40 56 ??"), (Hits{0, 4}));
    CHECK_EQ(find(data, "?? 40 56"), (Hits{3, 6}));
    CHECK_EQ(find(data, "33"), Hits{});
}

TEST(byte_pattern_wildcards_match_any_byte)
{
    const Bytes data{0x48, 0x81, 0xec, 0xb8, 0x00, 0x00, 0x00, 0x48, 0x81, 0xec, 0x20, 0x01, 0x00, 0x00};
    CHECK_EQ(find(data, "48 81 EC ?? ?? 00 00"), (Hits{0, 7}));
    CHECK_EQ(find(data, "48 81 EC B8 ?? 00 00"), (Hits{0}));
    CHECK_EQ(find(data, "48 ?? EC ? 01"), (Hits{7}));
}

TEST(byte_pattern_stops_at_max_hits)
{
    const Bytes data(64, 0xcc);
    CHECK_EQ(find(data, "CC CC", 2), (Hits{0, 1}));
    CHECK_EQ(find(data, "CC CC").size(), std::size_t{8});
    CHECK_EQ(find(data, "CC CC", 0), Hits{});
}

TEST(byte_pattern_never_reads_past_the_data)
{
    const Bytes data{0x41, 0x54, 0x41};
    CHECK_EQ(find(data, "41 54 41 56"), Hits{});
    CHECK_EQ(find(data, "?? 41 54 41"), Hits{});
    CHECK_EQ(find(data, "54 41 ??"), Hits{});
    CHECK_EQ(find(data, "41 ?? 41"), (Hits{0}));
    CHECK_EQ(find(Bytes{}, "41"), Hits{});
}

TEST(byte_pattern_anchor_inside_wildcards)
{
    // the longest known run is in the middle, so a hit near either edge depends on the offsets around it
    const Bytes data{0x01, 0xaa, 0xbb, 0xcc, 0x02, 0x03, 0xaa, 0xbb, 0xcc, 0x04};
    CHECK_EQ(find(data, "?? AA BB CC ??"), (Hits{0, 5}));
    CHECK_EQ(find(data, "01 ?? AA BB CC"), Hits{});
    CHECK_EQ(find(data, "03 AA BB CC ?? "), (Hits{5}));
    CHECK_EQ(find(data, "?? ?? AA BB CC"), (Hits{4}));
}

TEST(byte_pattern_finds_apply_brush_washes_in_build_22000268_bytes)
{
    // The first 79 bytes of AWashableCarMesh::ApplyBrushWashes in build 22000268, after some other code.
    Bytes data{0xcc, 0xcc, 0x40, 0x56, 0x57, 0x41, 0x54, 0x41, 0x56, 0x48, 0x81, 0xec, 0xb8, 0x00, 0x00, 0x00};
    const Bytes rest{0x48, 0x8b, 0x05, 0x13, 0xe4, 0x0a, 0x04, 0x48, 0x33, 0xc4, 0x48, 0x89, 0x84, 0x24,
                     0x88, 0x00, 0x00, 0x00, 0x48, 0x8b, 0xf1, 0x4c, 0x8b, 0xf2, 0x48, 0x8d, 0x4c, 0x24,
                     0x60, 0xff, 0x15, 0x5f, 0x10, 0xa7, 0x02, 0xba, 0xa0, 0x0f, 0x00, 0x00, 0x48, 0x8d,
                     0x4c, 0x24, 0x60, 0xff, 0x15, 0x57, 0x10, 0xa7, 0x02, 0x45, 0x33, 0xe4, 0x4c, 0x89,
                     0xa6, 0x10, 0x03, 0x00, 0x00, 0x41, 0x8b, 0xfc, 0x45, 0x39, 0x66, 0x08, 0x0f, 0x8e};
    data.insert(data.end(), rest.begin(), rest.end());
    const char* pattern = "40 56 57 41 54 41 56 48 81 EC ?? ?? ?? ?? 48 8B 05 ?? ?? ?? ?? 48 33 C4 "
                          "48 89 84 24 ?? ?? ?? ?? 48 8B F1 4C 8B F2 48 8D 4C 24 ?? FF 15 ?? ?? ?? ?? "
                          "BA A0 0F 00 00 48 8D 4C 24 ?? FF 15 ?? ?? ?? ?? 45 33 E4 4C 89 A6 ?? ?? ?? ?? "
                          "41 8B FC 45 39 66 08";
    CHECK_EQ(find(data, pattern), (Hits{2}));
    data[2 + 50] = 0xa1; // the spin count 4000 becomes 4001
    CHECK_EQ(find(data, pattern), Hits{});
}
