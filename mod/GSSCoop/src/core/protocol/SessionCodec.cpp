#include "Codec.h"
#include "core/Bytes.h"
#include "core/Version.h"

#include <algorithm>

namespace gsscoop::core
{
namespace
{

void write_identity(ByteWriter& w, const GameIdentity& id)
{
    w.str(id.mod_version);
    w.u32(id.game_build);
    const auto count = static_cast<std::uint8_t>(std::min(id.dlcs.size(), k_max_dlcs));
    w.u8(count);
    for (std::size_t i = 0; i < count; ++i)
    {
        w.u32(id.dlcs[i]);
    }
}

bool read_identity(ByteReader& r, GameIdentity& id)
{
    id.mod_version = r.str();
    id.game_build = r.u32();
    const std::uint8_t count = r.u8();
    if (count > k_max_dlcs)
    {
        return false;
    }
    for (std::uint8_t i = 0; i < count && r.ok(); ++i)
    {
        const std::uint32_t dlc = r.u32();
        if (!id.dlcs.empty() && dlc <= id.dlcs.back())
        {
            return false;
        }
        id.dlcs.push_back(dlc);
    }
    return true;
}

} // namespace

void write(ByteWriter& w, const HelloMsg& m)
{
    w.u16(m.protocol_version);
    w.str(m.name);
    w.str(m.map);
    write_identity(w, m.identity);
    w.u8(static_cast<std::uint8_t>(m.purpose));
    w.str(m.room);
    w.u64(m.rejoin_token);
    w.u64(m.player_key);
}

bool read(ByteReader& r, HelloMsg& m)
{
    m.protocol_version = r.u16();
    if (m.protocol_version != k_protocol_version)
    {
        r.skip_rest(); // the host only needs the version to reject it
        return true;
    }
    m.name = r.str();
    m.map = r.str();
    if (!read_identity(r, m.identity))
    {
        return false;
    }
    const std::uint8_t purpose = r.u8();
    m.purpose = static_cast<HelloPurpose>(purpose);
    m.room = r.str();
    m.rejoin_token = r.u64();
    m.player_key = r.u64();
    return purpose <= static_cast<std::uint8_t>(HelloPurpose::World);
}

void write(ByteWriter& w, const WelcomeMsg& m)
{
    w.u8(m.your_id);
    fields::write_value(w, m.players);
    write_identity(w, m.host);
    w.u64(m.rejoin_token);
}

bool read(ByteReader& r, WelcomeMsg& m)
{
    m.your_id = r.u8();
    if (!fields::read_value(r, m.players) || !read_identity(r, m.host))
    {
        return false;
    }
    m.rejoin_token = r.u64();
    return true;
}

} // namespace gsscoop::core
