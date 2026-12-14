#pragma once
// What players are told when their GSSCoop versions don't match: which side is older and who has to update.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace gsscoop::core
{

// The joiner's protocol is older or newer than the host's; the text goes to the joiner in the Reject.
std::string protocol_refusal(std::uint16_t joiner, std::uint16_t host, std::string_view host_mod);

// Same protocol, other mod version.
std::string mod_version_refusal(std::string_view joiner, std::string_view host);

// For the host, after it refused a joiner for its version. joiner_newer: nullopt when that can't be told.
std::string refused_joiner_note(std::optional<bool> joiner_newer);

// A Steam lobby carries the host's protocol and mod version; this is why it can't be joined.
std::string lobby_version_text(std::string_view host_protocol, std::uint16_t ours, std::string_view host_mod);

} // namespace gsscoop::core
