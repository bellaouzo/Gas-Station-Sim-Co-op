#include "Protocol.h"

#include "Codec.h"
#include "core/Bytes.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <type_traits>
#include <utility>

namespace gsscoop::core
{
namespace
{

template <std::size_t I> using MessageAt = std::variant_alternative_t<I, MessageVariant>;

template <std::size_t... I> consteval bool types_are_unique(std::index_sequence<I...>)
{
    const MsgType types[] = {MessageAt<I>::k_type...};
    for (std::size_t a = 0; a < sizeof...(I); ++a)
    {
        for (std::size_t b = a + 1; b < sizeof...(I); ++b)
        {
            if (types[a] == types[b])
            {
                return false;
            }
        }
    }
    return true;
}

constexpr auto k_all_messages = std::make_index_sequence<std::variant_size_v<MessageVariant>>{};
static_assert(types_are_unique(k_all_messages), "two messages share a MsgType");

} // namespace

const char* reject_reason_text(RejectReason reason)
{
    switch (reason)
    {
    case RejectReason::Version:
        return "different protocol version";
    case RejectReason::MapMismatch:
        return "different map or save";
    case RejectReason::Full:
        return "session is full";
    case RejectReason::GameBuild:
        return "different game version";
    case RejectReason::ModVersion:
        return "different mod version";
    case RejectReason::Kicked:
        return "kicked by host";
    case RejectReason::NoWorld:
        return "the host could not send its save";
    case RejectReason::WrongRoom:
        return "wrong room code";
    }
    return "rejected by host";
}

const char* host_leave_text(LeaveReason reason)
{
    switch (reason)
    {
    case LeaveReason::Stopped:
        return "the host stopped hosting";
    case LeaveReason::Quit:
        return "the host closed the game";
    case LeaveReason::LeftWorld:
        break;
    }
    return "the host left the game";
}

std::vector<std::uint32_t> normalize_dlcs(std::vector<std::uint32_t> dlcs)
{
    std::sort(dlcs.begin(), dlcs.end());
    dlcs.erase(std::unique(dlcs.begin(), dlcs.end()), dlcs.end());
    if (dlcs.size() > k_max_dlcs)
    {
        dlcs.resize(k_max_dlcs);
    }
    return dlcs;
}

DlcDiff diff_dlcs(const std::vector<std::uint32_t>& host, const std::vector<std::uint32_t>& client)
{
    DlcDiff diff;
    std::set_difference(host.begin(), host.end(), client.begin(), client.end(), std::back_inserter(diff.only_host));
    std::set_difference(client.begin(), client.end(), host.begin(), host.end(), std::back_inserter(diff.only_client));
    return diff;
}

namespace
{

template <class Msg> std::vector<Msg> split_poses(const Msg& msg)
{
    std::vector<Msg> parts;
    for (std::size_t i = 0; i < msg.poses.size(); i += k_max_poses_per_packet)
    {
        const std::size_t end = std::min(msg.poses.size(), i + k_max_poses_per_packet);
        Msg part{msg.seq, msg.time, {}};
        part.poses.assign(msg.poses.begin() + static_cast<std::ptrdiff_t>(i),
                          msg.poses.begin() + static_cast<std::ptrdiff_t>(end));
        parts.push_back(std::move(part));
    }
    return parts;
}

} // namespace

std::vector<AiTransformsMsg> split_transforms(const AiTransformsMsg& msg)
{
    return split_poses(msg);
}

std::vector<AiSnapMsg> split_snaps(const AiSnapMsg& msg)
{
    return split_poses(msg);
}

namespace
{

template <std::size_t... I> constexpr auto types_of(std::index_sequence<I...>)
{
    return std::array{MessageAt<I>::k_type...};
}

template <std::size_t... I> constexpr auto directions_of(std::index_sequence<I...>)
{
    return std::array{direction_of<MessageAt<I>>()...};
}

constexpr auto k_types = types_of(k_all_messages);
constexpr auto k_directions = directions_of(k_all_messages);

template <std::size_t... I> const void* held_by(const Message& msg, std::index_sequence<I...>)
{
    const void* held = nullptr;
    (void)((msg.index() == I && (held = std::get_if<I>(&msg), true)) || ...);
    return held;
}

template <std::size_t... I> void write_body(ByteWriter& w, MessageRef msg, std::index_sequence<I...>)
{
    (void)((MessageAt<I>::k_type == msg.type() && (write(w, msg.as<MessageAt<I>>()), true)) || ...);
}

template <std::size_t... I> Message copy_of(MessageRef msg, std::index_sequence<I...>)
{
    Message out;
    (void)((MessageAt<I>::k_type == msg.type() && (out.template emplace<I>(msg.as<MessageAt<I>>()), true)) || ...);
    return out;
}

} // namespace

MessageRef::MessageRef(const Message& msg)
    : m_type(k_types[msg.index()]), m_dir(k_directions[msg.index()]), m_msg(held_by(msg, k_all_messages))
{
}

Bytes encode(MessageRef msg, bool& truncated)
{
    ByteWriter w;
    w.u8(static_cast<std::uint8_t>(msg.type()));
    write_body(w, msg, k_all_messages);
    truncated = w.truncated();
    return w.take();
}

Bytes encode(MessageRef msg)
{
    bool truncated = false;
    return encode(msg, truncated);
}

Message to_message(MessageRef msg)
{
    return copy_of(msg, k_all_messages);
}

MsgType type_of(const Message& msg)
{
    return k_types[msg.index()];
}

} // namespace gsscoop::core
