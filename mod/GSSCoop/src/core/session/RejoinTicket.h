#pragma once
// Client: what it needs to get its slot back from a host after a lost connection or a crash. Kept in
// config/rejoin.txt as key=value lines.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace gsscoop::core
{

struct RejoinTicket
{
    std::uint64_t token{};
    std::int64_t expires{}; // unix seconds
    std::uint64_t lobby{};  // the Steam lobby joined for this host, 0 if none
    std::uint64_t steam_id{};
    std::string address;
    std::string room;
};

std::string format_ticket(const RejoinTicket& ticket);
// nullopt for a ticket without a token, a malformed one, or one past its expiry
std::optional<RejoinTicket> parse_ticket(std::string_view text, std::int64_t now);

} // namespace gsscoop::core
