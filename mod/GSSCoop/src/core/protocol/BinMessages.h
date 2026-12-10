#pragma once
// Trash bin fill (docs/systems/maintenance.md, "Implemented: trash bins"); part of the Message variant.
#include "core/Types.h"
#include "MsgType.h"

#include <cmath>
#include <tuple>

namespace gsscoop::core
{

// More than any bin holds; anything past it is garbage.
inline constexpr float k_max_bin_capacity = 100'000.f;

// Host: a bin's fill (ATrashBin.CurrentCapacity, bIsFullTrashBin), on change and to joiners.
struct BinStateMsg
{
    static constexpr MsgType k_type = MsgType::BinState;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId bin{k_no_entity};
    float capacity{};
    bool full{};

    static constexpr auto k_fields = std::tuple{&BinStateMsg::bin, &BinStateMsg::capacity, &BinStateMsg::full};
    bool valid() const
    {
        return bin != k_no_entity && std::isfinite(capacity) && capacity >= 0.f && capacity <= k_max_bin_capacity;
    }
};

// Client: its player threw something into a bin (one UpdateTrashBinCapacity call there).
struct BinFillMsg
{
    static constexpr MsgType k_type = MsgType::BinFill;
    static constexpr Direction k_dir = Direction::ToHost;
    NetId bin{k_no_entity};
    float amount{};
    bool ignore_limit{};

    static constexpr auto k_fields = std::tuple{&BinFillMsg::bin, &BinFillMsg::amount, &BinFillMsg::ignore_limit};
    bool valid() const
    {
        return bin != k_no_entity && std::isfinite(amount) && amount > 0.f && amount <= k_max_bin_capacity;
    }
};

} // namespace gsscoop::core
