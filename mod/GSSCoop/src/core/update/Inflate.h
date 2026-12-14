#pragma once
// Raw DEFLATE (RFC 1951), the compression in the release zips. Modelled on zlib's puff.c: small and strict
// rather than fast.
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace gsscoop::core
{

// Appends the decompressed bytes to out. False on corrupt data, or when it would grow past max_out bytes.
bool inflate(std::span<const std::uint8_t> in, std::size_t max_out, std::vector<std::uint8_t>& out);

} // namespace gsscoop::core
