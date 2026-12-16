#pragma once
// Little-endian binary writer/reader for the wire protocol (docs/protocol.md).
#include "Types.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace gsscoop::core
{

class ByteWriter
{
  public:
    // Most messages are under 64 bytes; a caller that knows better passes its own size.
    explicit ByteWriter(std::size_t size_hint = 64) { m_buf.reserve(size_hint); }

    void u8(std::uint8_t v);
    void u16(std::uint16_t v);
    void u32(std::uint32_t v);
    void u64(std::uint64_t v);
    void f32(float v);
    void f64(double v);
    void str(std::string_view s);               // u8 length + UTF-8 bytes, truncated to 255
    void blob(std::span<const std::uint8_t> b); // u16 length + raw bytes, truncated to 65535
    void vec3(const Vec3& v);
    void rot3(const Rot3& r);
    // writes a u8 list length, capped at 255; returns how many entries to write
    std::uint8_t count8(std::size_t size);
    // the same with a u16 length, capped at 65535
    std::uint16_t count16(std::size_t size);

    Bytes take() { return std::move(m_buf); }
    // something did not fit and was cut short
    bool truncated() const { return m_truncated; }

  private:
    void raw(const void* data, std::size_t size);
    Bytes m_buf;
    bool m_truncated{};
};

// Every read past the end returns a zero value and clears ok(); check ok() once at the end.
class ByteReader
{
  public:
    explicit ByteReader(std::span<const std::uint8_t> data) : m_data(data) {}

    std::uint8_t u8();
    std::uint16_t u16();
    std::uint32_t u32();
    std::uint64_t u64();
    float f32();
    double f64();
    std::string str();
    Bytes blob();
    Vec3 vec3();
    Rot3 rot3();

    void skip_rest() { m_pos = m_data.size(); }

    bool ok() const { return m_ok; }
    bool at_end() const { return m_pos == m_data.size(); }

  private:
    bool raw(void* out, std::size_t size);
    std::span<const std::uint8_t> m_data;
    std::size_t m_pos{};
    bool m_ok{true};
};

} // namespace gsscoop::core
