#include "Bytes.h"

#include <algorithm>
#include <bit>
#include <cstring>

static_assert(std::endian::native == std::endian::little, "wire format assumes a little-endian host");

namespace gsscoop::core
{

void ByteWriter::raw(const void* data, std::size_t size)
{
    const auto* p = static_cast<const std::uint8_t*>(data);
    m_buf.insert(m_buf.end(), p, p + size);
}

void ByteWriter::u8(std::uint8_t v)
{
    m_buf.push_back(v);
}
void ByteWriter::u16(std::uint16_t v)
{
    raw(&v, sizeof v);
}
void ByteWriter::u32(std::uint32_t v)
{
    raw(&v, sizeof v);
}
void ByteWriter::u64(std::uint64_t v)
{
    raw(&v, sizeof v);
}
void ByteWriter::f32(float v)
{
    raw(&v, sizeof v);
}
void ByteWriter::f64(double v)
{
    raw(&v, sizeof v);
}

void ByteWriter::str(std::string_view s)
{
    const auto len = count8(s.size());
    raw(s.data(), len);
}

void ByteWriter::blob(std::span<const std::uint8_t> b)
{
    m_truncated |= b.size() > 0xFFFF;
    const auto len = static_cast<std::uint16_t>(std::min<std::size_t>(b.size(), 0xFFFF));
    u16(len);
    raw(b.data(), len);
}

std::uint8_t ByteWriter::count8(std::size_t size)
{
    m_truncated |= size > 255;
    const auto count = static_cast<std::uint8_t>(std::min<std::size_t>(size, 255));
    u8(count);
    return count;
}

std::uint16_t ByteWriter::count16(std::size_t size)
{
    m_truncated |= size > 0xFFFF;
    const auto count = static_cast<std::uint16_t>(std::min<std::size_t>(size, 0xFFFF));
    u16(count);
    return count;
}

void ByteWriter::vec3(const Vec3& v)
{
    f32(v.x);
    f32(v.y);
    f32(v.z);
}

void ByteWriter::rot3(const Rot3& r)
{
    f32(r.pitch);
    f32(r.yaw);
    f32(r.roll);
}

bool ByteReader::raw(void* out, std::size_t size)
{
    if (!m_ok || m_data.size() - m_pos < size)
    {
        m_ok = false;
        std::memset(out, 0, size);
        return false;
    }
    std::memcpy(out, m_data.data() + m_pos, size);
    m_pos += size;
    return true;
}

std::uint8_t ByteReader::u8()
{
    std::uint8_t v;
    raw(&v, sizeof v);
    return v;
}

std::uint16_t ByteReader::u16()
{
    std::uint16_t v;
    raw(&v, sizeof v);
    return v;
}

std::uint32_t ByteReader::u32()
{
    std::uint32_t v;
    raw(&v, sizeof v);
    return v;
}

std::uint64_t ByteReader::u64()
{
    std::uint64_t v;
    raw(&v, sizeof v);
    return v;
}

float ByteReader::f32()
{
    float v;
    raw(&v, sizeof v);
    return v;
}

double ByteReader::f64()
{
    double v;
    raw(&v, sizeof v);
    return v;
}

std::string ByteReader::str()
{
    const std::uint8_t len = u8();
    std::string s(len, '\0');
    if (len > 0 && !raw(s.data(), len))
    {
        return {};
    }
    return s;
}

Bytes ByteReader::blob()
{
    const std::uint16_t len = u16();
    Bytes b(len);
    if (len > 0 && !raw(b.data(), len))
    {
        return {};
    }
    return b;
}

Vec3 ByteReader::vec3()
{
    Vec3 v;
    v.x = f32();
    v.y = f32();
    v.z = f32();
    return v;
}

Rot3 ByteReader::rot3()
{
    Rot3 r;
    r.pitch = f32();
    r.yaw = f32();
    r.roll = f32();
    return r;
}

} // namespace gsscoop::core
