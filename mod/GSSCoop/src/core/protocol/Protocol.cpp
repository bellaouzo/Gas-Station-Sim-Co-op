#include "Protocol.h"

#include "Codec.h"
#include "core/Bytes.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <type_traits>
#include <utility>

namespace gsscoop::core
{
namespace
{

template <std::size_t I> using MessageAt = std::variant_alternative_t<I, Message>;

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

constexpr auto k_all_messages = std::make_index_sequence<std::variant_size_v<Message>>{};
static_assert(types_are_unique(k_all_messages), "two messages share a MsgType");

template <class M> std::optional<Message> read_as(ByteReader& r)
{
    M m;
    if (!read(r, m))
    {
        return std::nullopt;
    }
    return Message{std::move(m)};
}

template <std::size_t... I> std::optional<Message> read_body(MsgType type, ByteReader& r, std::index_sequence<I...>)
{
    std::optional<Message> out;
    (void)((MessageAt<I>::k_type == type && (out = read_as<MessageAt<I>>(r), true)) || ...);
    return out;
}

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

std::vector<AiTransformsMsg> split_transforms(const AiTransformsMsg& msg)
{
    std::vector<AiTransformsMsg> parts;
    for (std::size_t i = 0; i < msg.poses.size(); i += k_max_poses_per_packet)
    {
        const std::size_t end = std::min(msg.poses.size(), i + k_max_poses_per_packet);
        AiTransformsMsg part{msg.seq, msg.time, {}};
        part.poses.assign(msg.poses.begin() + static_cast<std::ptrdiff_t>(i),
                          msg.poses.begin() + static_cast<std::ptrdiff_t>(end));
        parts.push_back(std::move(part));
    }
    return parts;
}

Bytes encode(const Message& msg, bool& truncated)
{
    ByteWriter w;
    std::visit(
        [&](const auto& m) {
            w.u8(static_cast<std::uint8_t>(std::decay_t<decltype(m)>::k_type));
            write(w, m);
        },
        msg);
    truncated = w.truncated();
    return w.take();
}

Bytes encode(const Message& msg)
{
    bool truncated = false;
    return encode(msg, truncated);
}

MsgType type_of(const Message& msg)
{
    return std::visit([](const auto& m) { return std::decay_t<decltype(m)>::k_type; }, msg);
}

std::optional<Message> decode(std::span<const std::uint8_t> data)
{
    ByteReader r(data);
    const auto type = static_cast<MsgType>(r.u8());
    if (!r.ok())
    {
        return std::nullopt;
    }
    auto msg = read_body(type, r, k_all_messages);
    if (!msg || !r.ok() || !r.at_end())
    {
        return std::nullopt;
    }
    return msg;
}

} // namespace gsscoop::core
