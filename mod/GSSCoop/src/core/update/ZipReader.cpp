#include "ZipReader.h"

#include "core/session/WorldTransfer.h"
#include "Inflate.h"

namespace gsscoop::core
{
namespace
{

constexpr std::uint32_t k_end_signature = 0x06054B50;
constexpr std::uint32_t k_central_signature = 0x02014B50;
constexpr std::uint32_t k_local_signature = 0x04034B50;
constexpr std::size_t k_end_size = 22;
constexpr std::size_t k_central_size = 46;
constexpr std::size_t k_local_size = 30;
constexpr std::uint16_t k_flag_encrypted = 1;

std::uint16_t u16(std::span<const std::uint8_t> b, std::size_t at)
{
    return static_cast<std::uint16_t>(b[at] | (b[at + 1] << 8));
}

std::uint32_t u32(std::span<const std::uint8_t> b, std::size_t at)
{
    return static_cast<std::uint32_t>(b[at]) | (static_cast<std::uint32_t>(b[at + 1]) << 8) |
           (static_cast<std::uint32_t>(b[at + 2]) << 16) | (static_cast<std::uint32_t>(b[at + 3]) << 24);
}

// The end of central directory record, searched backwards past a comment of up to 64 KiB.
std::optional<std::size_t> find_end(std::span<const std::uint8_t> zip)
{
    if (zip.size() < k_end_size)
    {
        return std::nullopt;
    }
    const std::size_t last = zip.size() - k_end_size;
    const std::size_t first = last > 0xFFFF ? last - 0xFFFF : 0;
    for (std::size_t at = last + 1; at-- > first;)
    {
        if (u32(zip, at) == k_end_signature && at + k_end_size + u16(zip, at + 20) == zip.size())
        {
            return at;
        }
    }
    return std::nullopt;
}

} // namespace

std::optional<std::vector<ZipEntry>> read_zip_entries(std::span<const std::uint8_t> zip, std::size_t max_entries)
{
    const auto end = find_end(zip);
    if (!end)
    {
        return std::nullopt;
    }
    const std::uint16_t disk = u16(zip, *end + 4);
    const std::uint16_t cd_disk = u16(zip, *end + 6);
    const std::uint16_t count = u16(zip, *end + 10);
    const std::uint32_t cd_size = u32(zip, *end + 12);
    const std::uint32_t cd_offset = u32(zip, *end + 16);
    if (disk != 0 || cd_disk != 0 || count != u16(zip, *end + 8) || count == 0xFFFF || count > max_entries ||
        cd_offset == 0xFFFFFFFFu || static_cast<std::uint64_t>(cd_offset) + cd_size > *end)
    {
        return std::nullopt;
    }
    std::vector<ZipEntry> entries;
    std::size_t at = cd_offset;
    const std::size_t cd_end = static_cast<std::size_t>(cd_offset) + cd_size;
    for (std::uint16_t i = 0; i < count; ++i)
    {
        if (at + k_central_size > cd_end || u32(zip, at) != k_central_signature)
        {
            return std::nullopt;
        }
        ZipEntry e;
        e.flags = u16(zip, at + 8);
        e.method = u16(zip, at + 10);
        e.crc = u32(zip, at + 16);
        e.packed_size = u32(zip, at + 20);
        e.size = u32(zip, at + 24);
        const std::size_t name_len = u16(zip, at + 28);
        const std::size_t extra_len = u16(zip, at + 30);
        const std::size_t comment_len = u16(zip, at + 32);
        e.header_offset = u32(zip, at + 42);
        const std::size_t next = at + k_central_size + name_len + extra_len + comment_len;
        if (next > cd_end || e.packed_size == 0xFFFFFFFFu || e.size == 0xFFFFFFFFu || e.header_offset == 0xFFFFFFFFu)
        {
            return std::nullopt;
        }
        e.name.assign(reinterpret_cast<const char*>(zip.data() + at + k_central_size), name_len);
        entries.push_back(std::move(e));
        at = next;
    }
    return entries;
}

std::optional<std::vector<std::uint8_t>> extract_zip_entry(std::span<const std::uint8_t> zip, const ZipEntry& entry,
                                                           std::size_t max_size)
{
    const std::size_t at = entry.header_offset;
    if (entry.size > max_size || (entry.flags & k_flag_encrypted) != 0 || at + k_local_size > zip.size() ||
        u32(zip, at) != k_local_signature)
    {
        return std::nullopt;
    }
    const std::size_t data = at + k_local_size + u16(zip, at + 26) + u16(zip, at + 28);
    if (data > zip.size() || zip.size() - data < entry.packed_size)
    {
        return std::nullopt;
    }
    const auto packed = zip.subspan(data, entry.packed_size);
    std::vector<std::uint8_t> out;
    if (entry.method == 0)
    {
        if (entry.packed_size != entry.size)
        {
            return std::nullopt;
        }
        out.assign(packed.begin(), packed.end());
    }
    else if (entry.method == 8)
    {
        out.reserve(entry.size);
        if (!inflate(packed, entry.size, out))
        {
            return std::nullopt;
        }
    }
    else
    {
        return std::nullopt;
    }
    if (out.size() != entry.size || crc32(out) != entry.crc)
    {
        return std::nullopt;
    }
    return out;
}

} // namespace gsscoop::core
