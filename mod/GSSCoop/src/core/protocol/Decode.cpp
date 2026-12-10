#include "Protocol.h"

#include "Codec.h"
#include "core/Bytes.h"

#include <cstddef>
#include <optional>
#include <span>
#include <utility>

namespace gsscoop::core
{
namespace
{

template <std::size_t I> using MessageAt = std::variant_alternative_t<I, MessageVariant>;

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

std::optional<Message> decode(std::span<const std::uint8_t> data)
{
    ByteReader r(data);
    const auto type = static_cast<MsgType>(r.u8());
    if (!r.ok())
    {
        return std::nullopt;
    }
    auto msg = read_body(type, r, std::make_index_sequence<std::variant_size_v<MessageVariant>>{});
    if (!msg || !r.ok() || !r.at_end())
    {
        return std::nullopt;
    }
    return msg;
}

} // namespace gsscoop::core
