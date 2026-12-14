#pragma once
// Reads the zips package.ps1 makes: stored or deflated entries, no zip64, no encryption, one disk.
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace gsscoop::core
{

struct ZipEntry
{
    std::string name; // as stored, with / between folders
    std::uint16_t flags{};
    std::uint16_t method{}; // 0 stored, 8 deflated
    std::uint32_t crc{};
    std::uint32_t packed_size{};
    std::uint32_t size{};
    std::uint32_t header_offset{};

    bool is_folder() const { return !name.empty() && name.back() == '/'; }
};

// The central directory. nullopt if this is not a zip that can be read, or it lists more than max_entries.
std::optional<std::vector<ZipEntry>> read_zip_entries(std::span<const std::uint8_t> zip,
                                                      std::size_t max_entries = 4096);

// An entry's bytes, checked against its CRC. nullopt if they can't be read or the entry is over max_size.
std::optional<std::vector<std::uint8_t>> extract_zip_entry(std::span<const std::uint8_t> zip, const ZipEntry& entry,
                                                           std::size_t max_size);

} // namespace gsscoop::core
