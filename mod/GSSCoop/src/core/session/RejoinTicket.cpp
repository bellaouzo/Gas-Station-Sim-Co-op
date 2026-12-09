#include "RejoinTicket.h"

#include <charconv>
#include <format>

namespace gsscoop::core
{
namespace
{

template <class T> bool parse_number(std::string_view text, T& out)
{
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), out);
    return error == std::errc{} && end == text.data() + text.size();
}

std::string_view trim(std::string_view s)
{
    while (!s.empty() && (s.back() == '\r' || s.back() == ' '))
    {
        s.remove_suffix(1);
    }
    while (!s.empty() && s.front() == ' ')
    {
        s.remove_prefix(1);
    }
    return s;
}

bool read_line(std::string_view key, std::string_view value, RejoinTicket& t)
{
    if (key == "token")
    {
        return parse_number(value, t.token);
    }
    if (key == "expires")
    {
        return parse_number(value, t.expires);
    }
    if (key == "lobby")
    {
        return parse_number(value, t.lobby);
    }
    if (key == "steam")
    {
        return parse_number(value, t.steam_id);
    }
    if (key == "address")
    {
        t.address = value;
    }
    else if (key == "room")
    {
        t.room = value;
    }
    return true; // unknown keys are skipped
}

} // namespace

std::string format_ticket(const RejoinTicket& t)
{
    return std::format("token={}\nexpires={}\nlobby={}\nsteam={}\naddress={}\nroom={}\n", t.token, t.expires, t.lobby,
                       t.steam_id, t.address, t.room);
}

std::optional<RejoinTicket> parse_ticket(std::string_view text, std::int64_t now)
{
    RejoinTicket t;
    while (!text.empty())
    {
        const auto end = text.find('\n');
        const std::string_view line = trim(text.substr(0, end));
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        if (line.empty())
        {
            continue;
        }
        const auto eq = line.find('=');
        if (eq == std::string_view::npos || !read_line(trim(line.substr(0, eq)), trim(line.substr(eq + 1)), t))
        {
            return std::nullopt;
        }
    }
    if (t.token == 0 || t.expires < now)
    {
        return std::nullopt;
    }
    return t;
}

} // namespace gsscoop::core
