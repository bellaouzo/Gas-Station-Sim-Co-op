#pragma once
#include <concepts>
#include <cstdint>
#include <span>
#include <string_view>

namespace gsscoop::core
{

// FNV-1a, 64 bit. Not for anything that has to resist a deliberate collision.
class Fnv1a
{
  public:
    Fnv1a& add(std::span<const std::uint8_t> bytes)
    {
        for (const std::uint8_t b : bytes)
        {
            m_hash = (m_hash ^ b) * 0x100000001b3ull;
        }
        return *this;
    }

    Fnv1a& add(std::string_view text)
    {
        for (const char c : text)
        {
            m_hash = (m_hash ^ static_cast<std::uint8_t>(c)) * 0x100000001b3ull;
        }
        return *this;
    }

    // Little-endian bytes, so the result is the same on every machine.
    template <std::integral T> Fnv1a& add_int(T value)
    {
        auto u = static_cast<std::uint64_t>(value);
        for (std::size_t i = 0; i < sizeof(T); ++i)
        {
            m_hash = (m_hash ^ static_cast<std::uint8_t>(u & 0xff)) * 0x100000001b3ull;
            u >>= 8;
        }
        return *this;
    }

    std::uint64_t value() const { return m_hash; }
    std::uint32_t value32() const { return static_cast<std::uint32_t>(m_hash ^ (m_hash >> 32)); }

  private:
    std::uint64_t m_hash{0xcbf29ce484222325ull};
};

} // namespace gsscoop::core
