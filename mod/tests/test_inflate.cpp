#include "Check.h"
#include "core/session/WorldTransfer.h"
#include "core/update/Inflate.h"
#include "core/update/ZipReader.h"

#include <cstdint>
#include <format>
#include <string>
#include <vector>

using namespace gsscoop::core;

namespace
{

using Bytes = std::vector<std::uint8_t>;

Bytes bytes_of(const std::string& s)
{
    return Bytes(s.begin(), s.end());
}

// .NET's DeflateStream (zlib) output for "hello hello hello": one fixed-Huffman block.
const Bytes k_fixed = {0xcb, 0x48, 0xcd, 0xc9, 0xc9, 0x57, 0xc8, 0x40, 0x90, 0x00};

// The same for dynamic_text(): one dynamic-Huffman block.
const Bytes k_dynamic = {
    0x95, 0xd5, 0x4d, 0x4e, 0xc3, 0x30, 0x14, 0x45, 0xe1, 0x39, 0xab, 0xf0, 0x02, 0x18, 0xe0, 0xf7, 0x62, 0x27,
    0x66, 0xca, 0x80, 0x05, 0x74, 0x05, 0x11, 0x35, 0x2a, 0x52, 0x68, 0x22, 0x92, 0xb2, 0xfe, 0x16, 0x89, 0xc1,
    0x7d, 0xc3, 0xb3, 0x80, 0x23, 0xff, 0x7d, 0xb6, 0x97, 0xaf, 0x6b, 0x4f, 0x2f, 0x69, 0xfd, 0x4c, 0xc7, 0xa5,
    0xa7, 0xf7, 0xd3, 0xe9, 0x6d, 0x5d, 0xb7, 0x74, 0xdb, 0xce, 0xf3, 0xd1, 0xd3, 0xd1, 0xf7, 0xe3, 0x35, 0x6d,
    0xb7, 0xef, 0x6d, 0x7f, 0x4e, 0xfb, 0xa5, 0x2f, 0xbf, 0x7d, 0x4f, 0xf3, 0xf5, 0xfc, 0x08, 0x3e, 0xe6, 0x9f,
    0xfd, 0x69, 0xf9, 0x8b, 0x33, 0x8d, 0xb3, 0xc4, 0x46, 0xe3, 0x41, 0x62, 0xa7, 0x71, 0x93, 0x78, 0xc0, 0xd3,
    0xae, 0x52, 0x17, 0x5a, 0x5b, 0x91, 0xba, 0xd2, 0xda, 0x75, 0xec, 0x11, 0xef, 0x99, 0xae, 0x7b, 0xa2, 0x75,
    0xd5, 0x2d, 0x6f, 0xb4, 0x9e, 0xf4, 0xb4, 0x33, 0x86, 0xe6, 0x5a, 0x63, 0x69, 0xa6, 0x53, 0xcf, 0xdc, 0xda,
    0xa8, 0x39, 0xd6, 0x36, 0x9a, 0xe6, 0xd8, 0x5b, 0xa8, 0xb1, 0x37, 0x0f, 0xfb, 0x8e, 0xc1, 0xd5, 0x30, 0x3a,
    0x16, 0xd7, 0x54, 0x7b, 0xc6, 0xe4, 0x3c, 0x1c, 0x3b, 0x36, 0x37, 0xea, 0xf3, 0x64, 0xd8, 0x5c, 0xd6, 0xb5,
    0x1b, 0x46, 0x57, 0x74, 0xf2, 0x86, 0xd1, 0x35, 0xbd, 0xea, 0x86, 0xd1, 0x0d, 0x4a, 0xde, 0x30, 0xba, 0x16,
    0x1e, 0x67, 0xac, 0x6e, 0x08, 0x6b, 0xc7, 0xea, 0x5a, 0x98, 0x3c, 0x56, 0x57, 0xc2, 0xb9, 0x63, 0x75, 0x93,
    0xd6, 0x18, 0x5d, 0x55, 0xf2, 0x8e, 0xd1, 0x99, 0xbe, 0x35, 0x8e, 0xd1, 0x4d, 0x3a, 0x79, 0xc7, 0xe8, 0x4a,
    0xf8, 0x56, 0x31, 0x3a, 0xd3, 0x1b, 0xe3, 0x18, 0xdd, 0xa4, 0xff, 0x93, 0x63, 0x74, 0x55, 0xcd, 0x3a, 0xff,
    0x5b, 0xc3, 0xc1, 0x61, 0x74, 0x39, 0x8c, 0xce, 0xd1, 0xe9, 0x75, 0x77, 0xae, 0xee, 0x3f, 0xbf, 0x03};

std::string dynamic_text()
{
    std::string text;
    for (int i = 0; i < 40; ++i)
    {
        text += std::format("line {} of the GSSCoop update test: pumps, shelves and {} cars\n", i, i * i % 97);
    }
    return text;
}

void put16(Bytes& b, std::uint32_t v)
{
    b.push_back(static_cast<std::uint8_t>(v));
    b.push_back(static_cast<std::uint8_t>(v >> 8));
}

void put32(Bytes& b, std::uint32_t v)
{
    put16(b, v & 0xFFFF);
    put16(b, v >> 16);
}

struct ZipFile
{
    std::string name;
    Bytes packed;
    std::uint16_t method{};
    std::uint32_t size{};
    std::uint32_t crc{};
};

ZipFile stored(const std::string& name, const std::string& text)
{
    const Bytes data = bytes_of(text);
    return {name, data, 0, static_cast<std::uint32_t>(data.size()), crc32(data)};
}

// A zip laid out the way .NET's ZipFile writes one.
Bytes make_zip(const std::vector<ZipFile>& files)
{
    Bytes zip, central;
    for (const auto& f : files)
    {
        const auto offset = static_cast<std::uint32_t>(zip.size());
        put32(zip, 0x04034B50);
        put16(zip, 20);
        put16(zip, 0);
        put16(zip, f.method);
        put32(zip, 0);
        put32(zip, f.crc);
        put32(zip, static_cast<std::uint32_t>(f.packed.size()));
        put32(zip, f.size);
        put16(zip, static_cast<std::uint32_t>(f.name.size()));
        put16(zip, 0);
        zip.insert(zip.end(), f.name.begin(), f.name.end());
        zip.insert(zip.end(), f.packed.begin(), f.packed.end());

        put32(central, 0x02014B50);
        put16(central, 20);
        put16(central, 20);
        put16(central, 0);
        put16(central, f.method);
        put32(central, 0);
        put32(central, f.crc);
        put32(central, static_cast<std::uint32_t>(f.packed.size()));
        put32(central, f.size);
        put16(central, static_cast<std::uint32_t>(f.name.size()));
        put16(central, 0);
        put16(central, 0);
        put16(central, 0);
        put16(central, 0);
        put32(central, 0);
        put32(central, offset);
        central.insert(central.end(), f.name.begin(), f.name.end());
    }
    const auto cd_offset = static_cast<std::uint32_t>(zip.size());
    zip.insert(zip.end(), central.begin(), central.end());
    put32(zip, 0x06054B50);
    put16(zip, 0);
    put16(zip, 0);
    put16(zip, static_cast<std::uint32_t>(files.size()));
    put16(zip, static_cast<std::uint32_t>(files.size()));
    put32(zip, static_cast<std::uint32_t>(central.size()));
    put32(zip, cd_offset);
    put16(zip, 0);
    return zip;
}

} // namespace

TEST(inflate_stored_fixed_and_dynamic_blocks)
{
    // a stored block: final bit, type 00, then LEN and NLEN
    Bytes stored_block = {0x01, 0x05, 0x00, 0xFA, 0xFF, 'h', 'e', 'l', 'l', 'o'};
    Bytes out;
    CHECK(inflate(stored_block, 100, out));
    CHECK_EQ(std::string(out.begin(), out.end()), std::string("hello"));

    out.clear();
    CHECK(inflate(k_fixed, 100, out));
    CHECK_EQ(std::string(out.begin(), out.end()), std::string("hello hello hello"));

    out.clear();
    const std::string text = dynamic_text();
    CHECK_EQ(text.size(), std::size_t{2503});
    CHECK(inflate(k_dynamic, text.size(), out));
    CHECK(std::string(out.begin(), out.end()) == text);
}

TEST(inflate_refuses_bad_or_oversized_data)
{
    Bytes out;
    CHECK(!inflate(k_dynamic, 2502, out)); // one byte more than allowed
    out.clear();
    CHECK(!inflate(Bytes(k_dynamic.begin(), k_dynamic.begin() + 100), 5000, out)); // cut short
    out.clear();
    CHECK(!inflate(Bytes{0x01, 0x05, 0x00, 0x00, 0x00, 'h'}, 100, out)); // NLEN wrong
    out.clear();
    CHECK(!inflate(Bytes{0x07}, 100, out)); // block type 3
    out.clear();
    CHECK(!inflate(Bytes{}, 100, out));
    // a fixed block whose first code is a distance back into nothing
    out.clear();
    CHECK(!inflate(Bytes{0x03, 0x02, 0x00}, 100, out));
    for (std::size_t i = 0; i < k_dynamic.size(); i += 7)
    {
        Bytes broken = k_dynamic;
        broken[i] ^= 0x5A;
        out.clear();
        const bool ok = inflate(broken, 2503, out);
        CHECK(!ok || out.size() <= 2503); // never runs past the limit, whatever the input
    }
}

TEST(zip_reads_entries_and_checks_them)
{
    const std::string text = dynamic_text();
    const Bytes text_bytes = bytes_of(text);
    ZipFile deflated{"Win64/ue4ss/Mods/GSSCoop/ui/notes.txt", k_dynamic, 8, static_cast<std::uint32_t>(text.size()),
                     crc32(text_bytes)};
    const Bytes zip = make_zip(
        {stored("Win64/ue4ss/Mods/GSSCoop/dlls/main.dll", "MZ fake dll"), deflated, stored("Win64/ue4ss/Mods/", "")});
    const auto entries = read_zip_entries(zip);
    CHECK(entries && entries->size() == 3);
    if (!entries || entries->size() != 3)
    {
        return;
    }
    CHECK_EQ((*entries)[0].name, std::string("Win64/ue4ss/Mods/GSSCoop/dlls/main.dll"));
    CHECK((*entries)[2].is_folder());
    const auto dll = extract_zip_entry(zip, (*entries)[0], 1000);
    CHECK(dll && std::string(dll->begin(), dll->end()) == "MZ fake dll");
    const auto notes = extract_zip_entry(zip, (*entries)[1], 10000);
    CHECK(notes && *notes == text_bytes);
    CHECK(!extract_zip_entry(zip, (*entries)[1], 100)); // over the size limit

    ZipEntry wrong_crc = (*entries)[0];
    wrong_crc.crc ^= 1;
    CHECK(!extract_zip_entry(zip, wrong_crc, 1000));
    ZipEntry encrypted = (*entries)[0];
    encrypted.flags = 1;
    CHECK(!extract_zip_entry(zip, encrypted, 1000));
    ZipEntry past_end = (*entries)[0];
    past_end.header_offset = static_cast<std::uint32_t>(zip.size());
    CHECK(!extract_zip_entry(zip, past_end, 1000));
}

TEST(zip_refuses_what_it_cannot_read)
{
    const Bytes zip = make_zip({stored("a.txt", "abc")});
    CHECK(read_zip_entries(zip).has_value());
    CHECK(!read_zip_entries(Bytes(zip.begin(), zip.end() - 1)));
    CHECK(!read_zip_entries(bytes_of("not a zip at all, just some text that is long enough")));
    CHECK(!read_zip_entries(Bytes{}));
    CHECK(!read_zip_entries(make_zip({stored("a", "1"), stored("b", "2")}), 1)); // too many entries
    Bytes bad_offset = zip;
    bad_offset[bad_offset.size() - 6] = 0xFF; // central directory offset points past its end
    CHECK(!read_zip_entries(bad_offset));
}
