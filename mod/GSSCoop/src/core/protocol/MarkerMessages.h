#pragma once
// Markers players put on what they look at (core/sync/Markers.h); part of the Message variant in Protocol.h.
#include "Checks.h"
#include "core/Types.h"
#include "MsgType.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <tuple>

namespace gsscoop::core
{

// What a marker is on, which picks its label.
enum class MarkerKind : std::uint8_t
{
    Spot, // nothing with a label
    Product,
    Shelf,
    Pump,
    Register,
    Car,
    CarPart,
    Customer,
    Worker,
    Trash,
    Bin,
    Box,
    CarWash,
};

inline constexpr MarkerKind k_last_marker_kind = MarkerKind::CarWash;
inline constexpr std::size_t k_max_marker_detail = 32;

// Short printable ASCII, as marker_target makes it from class names.
inline bool plain_marker_detail(const std::string& text)
{
    return text.size() <= k_max_marker_detail &&
           std::all_of(text.begin(), text.end(), [](char c) { return c >= 0x20 && c < 0x7F; });
}

// Any player to the host, which checks it and passes it on with sender set.
struct PlayerMarkerMsg
{
    static constexpr MsgType k_type = MsgType::PlayerMarker;
    static constexpr Direction k_dir = Direction::Both;
    PlayerId sender{k_no_player};
    Vec3 pos;
    MarkerKind kind{MarkerKind::Spot};
    std::string detail; // what the product or shelf holds ("Soft drinks"); empty for the rest

    static constexpr auto k_fields =
        std::tuple{&PlayerMarkerMsg::sender, &PlayerMarkerMsg::pos, &PlayerMarkerMsg::kind, &PlayerMarkerMsg::detail};
    bool valid() const { return plausible_pos(pos) && kind <= k_last_marker_kind && plain_marker_detail(detail); }
};

// The sender took its marker away. Routed like PlayerMarker.
struct MarkerClearMsg
{
    static constexpr MsgType k_type = MsgType::MarkerClear;
    static constexpr Direction k_dir = Direction::Both;
    PlayerId sender{k_no_player};

    static constexpr auto k_fields = std::tuple{&MarkerClearMsg::sender};
};

} // namespace gsscoop::core
