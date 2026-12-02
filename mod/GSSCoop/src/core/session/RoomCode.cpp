#include "RoomCode.h"

#include <format>

namespace gsscoop::core
{

std::string make_room_code(std::uint64_t random)
{
    std::string code;
    for (std::size_t i = 0; i < k_room_code_length; ++i)
    {
        code.push_back(k_room_code_alphabet[random % k_room_code_alphabet.size()]);
        random /= k_room_code_alphabet.size();
    }
    return code;
}

std::string normalize_room_code(std::string_view code)
{
    while (!code.empty() && (code.front() == ' ' || code.front() == '\t'))
    {
        code.remove_prefix(1);
    }
    while (!code.empty() && (code.back() == ' ' || code.back() == '\t'))
    {
        code.remove_suffix(1);
    }
    std::string out(code);
    for (char& c : out)
    {
        if (c >= 'a' && c <= 'z')
        {
            c = static_cast<char>(c - 'a' + 'A');
        }
    }
    return out;
}

bool room_matches(std::string_view host_room, std::string_view client_room)
{
    const std::string host = normalize_room_code(host_room);
    return host.empty() || host == normalize_room_code(client_room);
}

std::string room_code_key(std::string_view code)
{
    // FNV-1a, salted so the key isn't a hash anyone else uses for the same text
    std::uint64_t hash = 0xcbf29ce484222325ull;
    for (const char c : "gsscoop-room:" + normalize_room_code(code))
    {
        hash = (hash ^ static_cast<std::uint8_t>(c)) * 0x100000001b3ull;
    }
    return std::format("{:016x}", hash);
}

} // namespace gsscoop::core
