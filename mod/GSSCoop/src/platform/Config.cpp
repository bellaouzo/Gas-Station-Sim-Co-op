#include "Config.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include <fstream>
#include <system_error>

namespace gsscoop::platform
{
namespace
{

constexpr const char* k_default_ini = R"(; GSSCoop configuration. Delete this file to regenerate defaults.

[Player]
; Name shown to other players.
Name=Player

[Network]
; Address the Join key (F8) connects to. LAN IP of the host, or 127.0.0.1 for two instances on one PC.
JoinAddress=127.0.0.1
; UDP port the host listens on and clients connect to. Forward/allow it in the firewall for internet play.
Port=7777

[Features]
; Show other players as puppets and send your position (1 = on, 0 = off).
SyncPlayers=1
; Extra log lines in UE4SS.log (1 = on).
VerboseLog=0
)";

std::string read_string(const std::wstring& file, const wchar_t* section, const wchar_t* key, const std::string& def)
{
    wchar_t buf[256]{};
    const std::wstring wdef(def.begin(), def.end());
    GetPrivateProfileStringW(section, key, wdef.c_str(), buf, static_cast<DWORD>(std::size(buf)), file.c_str());
    const int len = WideCharToMultiByte(CP_UTF8, 0, buf, -1, nullptr, 0, nullptr, nullptr);
    std::string out(len > 0 ? len - 1 : 0, '\0');
    if (len > 1)
    {
        WideCharToMultiByte(CP_UTF8, 0, buf, -1, out.data(), len, nullptr, nullptr);
    }
    return out;
}

int read_int(const std::wstring& file, const wchar_t* section, const wchar_t* key, int def)
{
    return static_cast<int>(GetPrivateProfileIntW(section, key, def, file.c_str()));
}

} // namespace

Config load_or_create_config(const std::filesystem::path& path)
{
    std::error_code ec;
    if (!std::filesystem::exists(path, ec))
    {
        std::filesystem::create_directories(path.parent_path(), ec);
        std::ofstream(path) << k_default_ini;
    }

    Config c;
    const std::wstring file = path.wstring();
    c.player_name = read_string(file, L"Player", L"Name", c.player_name);
    c.join_address = read_string(file, L"Network", L"JoinAddress", c.join_address);
    const int port = read_int(file, L"Network", L"Port", c.port);
    c.port = (port > 0 && port < 65536) ? static_cast<std::uint16_t>(port) : std::uint16_t{7777};
    c.sync_players = read_int(file, L"Features", L"SyncPlayers", 1) != 0;
    c.verbose_log = read_int(file, L"Features", L"VerboseLog", 0) != 0;
    return c;
}

} // namespace gsscoop::platform
