#pragma once
// Bump k_mod_version per SemVer with every release (also CHANGELOG.md).
// Bump k_protocol_version on ANY wire-format change (also docs/protocol.md).
#include <cstdint>

namespace gsscoop::core
{

inline constexpr const char* k_mod_version = "0.1.0";
inline constexpr std::uint16_t k_protocol_version = 1;

inline constexpr std::uint16_t k_default_port = 7777;
inline constexpr int k_max_players = 4;
inline constexpr double k_send_interval = 1.0 / 20.0;  // seconds between local transform sends

} // namespace gsscoop::core
