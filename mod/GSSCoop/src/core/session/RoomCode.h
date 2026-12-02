#pragma once
// Room codes: a host's code is checked against every Hello and, when hosting by code, also finds the
// host's Steam lobby. Pure functions.
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace gsscoop::core
{

// no 0/O, 1/I, so a code read out loud or off a screen comes back the same
inline constexpr std::string_view k_room_code_alphabet = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
inline constexpr std::size_t k_room_code_length = 6;

// A new code from 30 bits of random.
std::string make_room_code(std::uint64_t random);

// Trimmed and in upper case, the form codes are compared and hashed in.
std::string normalize_room_code(std::string_view code);

// Codes match after normalizing. A host without one accepts any.
bool room_matches(std::string_view host_room, std::string_view client_room);

// What a lobby found by code is tagged with. A hash, so listing lobbies doesn't hand out the code.
std::string room_code_key(std::string_view code);

} // namespace gsscoop::core
