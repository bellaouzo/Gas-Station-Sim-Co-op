#pragma once
// Desync checks (docs/systems/desync.md); part of the Message variant.
#include "MsgType.h"

#include <cmath>
#include <cstdint>
#include <tuple>

namespace gsscoop::core
{

namespace digest_part
{
inline constexpr std::uint8_t k_money = 1;
inline constexpr std::uint8_t k_time = 2;
inline constexpr std::uint8_t k_entities = 4;
inline constexpr std::uint8_t k_shelves = 8;
inline constexpr std::uint8_t k_warehouse = 16;
inline constexpr std::uint8_t k_tank = 32;
inline constexpr std::uint8_t k_all = 63;
} // namespace digest_part

// A summary of the shared state one machine holds. parts says which fields were filled in.
struct StateDigest
{
    std::uint8_t parts{};
    float money{};
    std::uint32_t minutes{}; // game clock, days * 1440 + hours * 60 + minutes
    std::uint32_t entities{};
    std::uint32_t entity_hash{};
    std::uint32_t shelf_hash{};
    std::uint32_t warehouse_hash{};
    float tank{}; // litres

    static constexpr auto k_fields = std::tuple{
        &StateDigest::parts,       &StateDigest::money,      &StateDigest::minutes,        &StateDigest::entities,
        &StateDigest::entity_hash, &StateDigest::shelf_hash, &StateDigest::warehouse_hash, &StateDigest::tank};
    bool valid() const { return parts <= digest_part::k_all && std::isfinite(money) && std::isfinite(tank); }
};

// Host: its digest, every 10 s.
struct StateDigestMsg
{
    static constexpr MsgType k_type = MsgType::StateDigest;
    static constexpr Direction k_dir = Direction::ToClient;
    StateDigest digest;

    static constexpr auto k_fields = std::tuple{&StateDigestMsg::digest};
    bool valid() const { return digest.valid(); }
};

// Client: these parts stayed different from the host's; send them again.
struct ResyncRequestMsg
{
    static constexpr MsgType k_type = MsgType::ResyncRequest;
    static constexpr Direction k_dir = Direction::ToHost;
    std::uint8_t parts{};

    static constexpr auto k_fields = std::tuple{&ResyncRequestMsg::parts};
    bool valid() const { return parts != 0 && parts <= digest_part::k_all; }
};

} // namespace gsscoop::core
