#include "Check.h"
#include "core/Bytes.h"

#include <cstddef>
#include <cstdint>
#include <string>

using namespace gsscoop::core;

TEST(bytes_round_trip_all_types)
{
    ByteWriter w;
    w.u8(0xAB);
    w.u16(0xBEEF);
    w.u32(0xDEADBEEF);
    w.f32(-1.5f);
    w.f64(1234.5678);
    w.str("hello");
    w.str("");
    w.vec3({1.0f, 2.0f, 3.0f});
    w.rot3({10.0f, -170.0f, 0.5f});
    const Bytes buf = w.take();

    ByteReader r(buf);
    CHECK_EQ(r.u8(), 0xAB);
    CHECK_EQ(r.u16(), 0xBEEF);
    CHECK_EQ(r.u32(), 0xDEADBEEFu);
    CHECK_EQ(r.f32(), -1.5f);
    CHECK_EQ(r.f64(), 1234.5678);
    CHECK_EQ(r.str(), std::string("hello"));
    CHECK_EQ(r.str(), std::string());
    const Vec3 v = r.vec3();
    CHECK(v.x == 1.0f && v.y == 2.0f && v.z == 3.0f);
    const Rot3 rot = r.rot3();
    CHECK(rot.pitch == 10.0f && rot.yaw == -170.0f && rot.roll == 0.5f);
    CHECK(r.ok());
    CHECK(r.at_end());
}

TEST(bytes_little_endian_layout)
{
    ByteWriter w;
    w.u16(0x1234);
    w.u32(0x01020304);
    const Bytes buf = w.take();
    CHECK_EQ(buf, (Bytes{0x34, 0x12, 0x04, 0x03, 0x02, 0x01}));
}

TEST(bytes_read_past_end_clears_ok)
{
    const Bytes buf{0x01, 0x02, 0x03};
    ByteReader r(buf);
    CHECK_EQ(r.u16(), 0x0201);
    CHECK(r.ok());
    CHECK_EQ(r.u32(), 0u); // only one byte left
    CHECK(!r.ok());
    CHECK_EQ(r.u8(), 0); // stays failed even though a byte remains
    CHECK(!r.ok());
}

TEST(bytes_read_from_empty)
{
    ByteReader r({});
    CHECK_EQ(r.f64(), 0.0);
    CHECK(!r.ok());
}

TEST(bytes_string_longer_than_data_fails)
{
    const Bytes buf{5, 'a', 'b'}; // claims 5 bytes, has 2
    ByteReader r(buf);
    CHECK_EQ(r.str(), std::string());
    CHECK(!r.ok());
}

TEST(bytes_string_truncates_at_255)
{
    const std::string long_name(300, 'x');
    ByteWriter w;
    w.str(long_name);
    const Bytes buf = w.take();
    CHECK_EQ(buf.size(), std::size_t{256});
    CHECK_EQ(buf[0], 255);

    CHECK(w.truncated());

    ByteReader r(buf);
    const std::string back = r.str();
    CHECK_EQ(back, std::string(255, 'x'));
    CHECK(r.ok());
    CHECK(r.at_end());
}

TEST(bytes_count8_caps_and_flags)
{
    ByteWriter ok;
    CHECK_EQ(ok.count8(255), std::uint8_t{255});
    CHECK(!ok.truncated());

    ByteWriter cut;
    CHECK_EQ(cut.count8(300), std::uint8_t{255});
    CHECK(cut.truncated());
    const Bytes buf = cut.take();
    CHECK(buf.size() == 1 && buf[0] == 255);
}

TEST(bytes_string_exactly_255_is_kept)
{
    const std::string name(255, 'y');
    ByteWriter w;
    w.str(name);
    CHECK(!w.truncated());
    const Bytes buf = w.take();
    ByteReader r(buf);
    CHECK_EQ(r.str(), name);
    CHECK(r.at_end());
}

TEST(bytes_writer_reserves_up_front)
{
    ByteWriter w;
    for (int i = 0; i < 8; ++i)
    {
        w.u64(static_cast<std::uint64_t>(i));
    }
    const Bytes small = w.take();
    CHECK_EQ(small.size(), std::size_t{64});
    CHECK(small.capacity() >= 64);

    ByteWriter hinted(4096);
    hinted.u8(1);
    CHECK(hinted.take().capacity() >= 4096);
}

TEST(bytes_writer_grows_past_its_hint)
{
    ByteWriter w(4);
    for (std::uint32_t i = 0; i < 100; ++i)
    {
        w.u32(i);
    }
    const Bytes buf = w.take();
    CHECK_EQ(buf.size(), std::size_t{400});
    ByteReader r(buf);
    for (std::uint32_t i = 0; i < 100; ++i)
    {
        CHECK_EQ(r.u32(), i);
    }
    CHECK(r.ok());
    CHECK(r.at_end());
}
