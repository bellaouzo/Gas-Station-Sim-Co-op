#include "Codec.h"
#include "core/Bytes.h"
#include "Protocol.h"

#include <cstddef>
#include <optional>
#include <span>
#include <utility>
#include <variant>

namespace gsscoop::core
{
namespace
{

template <std::size_t I> using MessageAt = std::variant_alternative_t<I, MessageVariant>;

// Built by index: picking the alternative from the type costs the compiler a search through all of them.
template <std::size_t I> bool read_as(ByteReader& r, std::optional<Message>& out)
{
    MessageAt<I> m;
    if (read(r, m))
    {
        out.emplace(std::in_place_index<I>, std::move(m));
    }
    return true;
}

template <std::size_t... I> std::optional<Message> read_body(MsgType type, ByteReader& r, std::index_sequence<I...>)
{
    std::optional<Message> out;
    (void)((MessageAt<I>::k_type == type && read_as<I>(r, out)) || ...);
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
