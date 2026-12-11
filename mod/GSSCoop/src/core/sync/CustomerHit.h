#pragma once
// A client's player hitting one of the host's customers (docs/systems/customers.md, "Implemented: hits").
// The client's copy of the customer doesn't react; the host's customer takes the hit, and its reaction
// reaches everyone like any other.
#include "core/protocol/ActionMessages.h"

#include <optional>
#include <span>

namespace gsscoop::core
{

// entity: the customer's CustomerSpawn id; args are the f32 damage
inline constexpr ActionId k_action_hit_customer = 161;

inline constexpr float k_max_hit_damage = 100000.f;
inline constexpr double k_hit_cooldown = 0.25; // per customer: a rolling item hits many times

Bytes encode_hit(float damage);
// Rejects a damage that isn't a positive finite number up to k_max_hit_damage.
std::optional<float> decode_hit(std::span<const std::uint8_t> data);

} // namespace gsscoop::core
