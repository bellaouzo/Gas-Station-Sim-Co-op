#pragma once
// The generic field mirror and call forwarding (docs/protocol.md, "Mirrored values and forwarded calls");
// part of the Message variant. Entries are indexes into tables compiled into the mod, so both sides match
// as long as the protocol version does.
#include "core/Types.h"
#include "MsgType.h"

#include <cstddef>
#include <cstdint>
#include <tuple>
#include <vector>

namespace gsscoop::core
{

inline constexpr std::size_t k_max_mirror_text = 4096;

// One property or parameter as Unreal's export text (UTF-8).
struct TextValue
{
    std::uint8_t index{}; // into the entry's field list, or the function's parameters
    Bytes text;

    static constexpr auto k_fields = std::tuple{&TextValue::index, &TextValue::text};
    bool valid() const { return text.size() <= k_max_mirror_text; }
};

struct FieldValuesMsg
{
    static constexpr MsgType k_type = MsgType::FieldValues;
    static constexpr Direction k_dir = Direction::ToClient;
    std::uint16_t entry{};
    NetId entity{k_no_entity}; // k_no_entity for a singleton entry
    std::vector<TextValue> values;

    static constexpr auto k_fields =
        std::tuple{&FieldValuesMsg::entry, &FieldValuesMsg::entity, &FieldValuesMsg::values};
};

struct ForwardedCallMsg
{
    static constexpr MsgType k_type = MsgType::ForwardedCall;
    static constexpr Direction k_dir = Direction::ToClient;
    std::uint16_t entry{};
    NetId entity{k_no_entity}; // the object it ran on; k_no_entity for a singleton entry
    std::vector<TextValue> args;

    static constexpr auto k_fields =
        std::tuple{&ForwardedCallMsg::entry, &ForwardedCallMsg::entity, &ForwardedCallMsg::args};
};

} // namespace gsscoop::core
