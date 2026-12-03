#pragma once
// bump k_mod_version every release and k_protocol_version on any wire format change
#include <cstdint>

namespace gsscoop::core
{

inline constexpr const char* k_mod_version = "0.1.0-alpha";
inline constexpr std::uint16_t k_protocol_version = 24;

inline constexpr std::uint16_t k_default_port = 7777;
inline constexpr int k_max_players = 4;
inline constexpr double k_send_interval = 1.0 / 20.0;  // seconds between local transform sends

} // namespace gsscoop::core
