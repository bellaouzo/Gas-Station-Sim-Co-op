#include "VersionAdvice.h"

#include "SemVer.h"

#include <charconv>
#include <format>

namespace gsscoop::core
{
namespace
{

constexpr const char* k_update_yours = "update GSSCoop with the Update button on the main menu";
constexpr const char* k_host_updates = "the host needs to update GSSCoop";

std::string mod_part(std::string_view mod)
{
    return mod.empty() ? std::string{} : std::format(", GSSCoop {}", mod);
}

} // namespace

std::string protocol_refusal(std::uint16_t joiner, std::uint16_t host, std::string_view host_mod)
{
    if (joiner < host)
    {
        return std::format("your GSSCoop is older than the host's (protocol {}, the host has {}{}); {}", joiner, host,
                           mod_part(host_mod), k_update_yours);
    }
    return std::format("the host's GSSCoop is older than yours (protocol {}{}, you have {}); {}", host,
                       mod_part(host_mod), joiner, k_host_updates);
}

std::string mod_version_refusal(std::string_view joiner, std::string_view host)
{
    if (is_newer_version(host, joiner))
    {
        return std::format("your GSSCoop {} is older than the host's {}; {}", joiner, host, k_update_yours);
    }
    if (is_newer_version(joiner, host))
    {
        return std::format("the host's GSSCoop {} is older than yours ({}); {}", host, joiner, k_host_updates);
    }
    return std::format("GSSCoop {} != host GSSCoop {}; install the same version", joiner, host);
}

std::string refused_joiner_note(std::optional<bool> joiner_newer)
{
    if (!joiner_newer)
    {
        return "A player with another GSSCoop version could not join";
    }
    return *joiner_newer ? "A player with a newer GSSCoop could not join; update GSSCoop from the main menu"
                         : "A player with an older GSSCoop could not join; they need to update";
}

std::string lobby_version_text(std::string_view host_protocol, std::uint16_t ours, std::string_view host_mod)
{
    unsigned theirs = 0;
    const auto [end, ec] = std::from_chars(host_protocol.data(), host_protocol.data() + host_protocol.size(), theirs);
    if (ec != std::errc{} || end != host_protocol.data() + host_protocol.size())
    {
        return std::format("the host runs co-op protocol {} and you have {}; install the same GSSCoop version",
                           host_protocol, ours);
    }
    if (theirs > ours)
    {
        return std::format("the host has a newer GSSCoop (protocol {}{}, you have {}); {}", theirs, mod_part(host_mod),
                           ours, k_update_yours);
    }
    return std::format("the host has an older GSSCoop (protocol {}{}, you have {}); {}", theirs, mod_part(host_mod),
                       ours, k_host_updates);
}

} // namespace gsscoop::core
