#include "SaveGuard.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <format>
#include <fstream>
#include <optional>
#include <system_error>
#include <vector>
#include <Windows.h>

namespace gsscoop::platform
{
namespace
{

namespace fs = std::filesystem;

SaveGuardResult fail(const std::string& what, const fs::path& path, const std::error_code& ec)
{
    return SaveGuardResult{false, 0, 0, std::format("{} {}: {}", what, path.string(), ec.message())};
}

std::vector<fs::path> files_in(const fs::path& dir, bool world_saves_only)
{
    std::vector<fs::path> out;
    std::error_code ec;
    fs::directory_iterator it(dir, ec);
    for (; !ec && it != fs::directory_iterator(); it.increment(ec))
    {
        if (it->is_regular_file(ec) && (!world_saves_only || is_world_save(it->path().filename().string())))
        {
            out.push_back(it->path());
        }
    }
    return out;
}

bool same_file(const fs::path& a, const fs::path& b)
{
    std::error_code e1, e2, e3, e4;
    const auto size_a = fs::file_size(a, e1);
    const auto size_b = fs::file_size(b, e2);
    const auto time_a = fs::last_write_time(a, e3);
    const auto time_b = fs::last_write_time(b, e4);
    return !e1 && !e2 && !e3 && !e4 && size_a == size_b && time_a == time_b;
}

// Copies with the source's write time, which same_file() relies on.
bool copy_exact(const fs::path& from, const fs::path& to, std::error_code& ec)
{
    fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
    if (ec)
    {
        return false;
    }
    const auto time = fs::last_write_time(from, ec);
    if (!ec)
    {
        fs::last_write_time(to, time, ec);
    }
    return !ec;
}

// "20261213-195301" is 1, "20261213-195301-2" is 2; nullopt for any other name.
std::optional<int> set_aside_number(std::string_view name)
{
    const auto digits = [&](std::size_t from, std::size_t count) {
        return name.size() >= from + count && std::all_of(name.begin() + from, name.begin() + from + count,
                                                          [](char c) { return c >= '0' && c <= '9'; });
    };
    if (!digits(0, 8) || name.size() < 15 || name[8] != '-' || !digits(9, 6))
    {
        return std::nullopt;
    }
    if (name.size() == 15)
    {
        return 1;
    }
    int n = 0;
    const auto rest = name.substr(16);
    if (name[15] != '-' || rest.empty() ||
        std::from_chars(rest.data(), rest.data() + rest.size(), n).ptr != rest.data() + rest.size() || n < 2)
    {
        return std::nullopt;
    }
    return n;
}

fs::path new_set_aside_dir(const fs::path& root)
{
    const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    const std::string stamp = std::format("{:%Y%m%d-%H%M%S}", now);
    fs::path dir = root / stamp;
    std::error_code ec;
    for (int i = 2; fs::exists(dir, ec); ++i)
    {
        dir = root / std::format("{}-{}", stamp, i);
    }
    return dir;
}

std::optional<DWORD> marker_pid(const fs::path& marker)
{
    std::ifstream in(marker);
    std::string line;
    while (std::getline(in, line))
    {
        DWORD pid = 0;
        if (line.starts_with("pid=") &&
            std::from_chars(line.data() + 4, line.data() + line.size(), pid).ec == std::errc{})
        {
            return pid;
        }
    }
    return std::nullopt;
}

std::wstring image_name(HANDLE process)
{
    wchar_t buffer[MAX_PATH]{};
    DWORD size = MAX_PATH;
    if (!QueryFullProcessImageNameW(process, 0, buffer, &size))
    {
        return {};
    }
    return fs::path(std::wstring(buffer, size)).filename().wstring();
}

// Running, and the same program as us (a PID can be reused by anything once its owner exits).
bool same_program_running(DWORD pid)
{
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process)
    {
        return false;
    }
    DWORD code = 0;
    const bool running = GetExitCodeProcess(process, &code) && code == STILL_ACTIVE;
    const bool same = running && image_name(process) == image_name(GetCurrentProcess());
    CloseHandle(process);
    return same;
}

} // namespace

bool is_world_save(std::string_view name)
{
    if (name == "SaveSlots.sav")
    {
        return true;
    }
    return name.ends_with(".sav") && (name.starts_with("AutoSave") || name.starts_with("GameSave_"));
}

std::wstring saved_dir_name(std::wstring_view command_line)
{
    // Same rule as FPaths::ProjectSavedDir in the shipped exe. launch-two.ps1 gives the client its own folder.
    constexpr std::wstring_view token = L"-saveddirsuffix=";
    const auto lower = [](wchar_t c) { return c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c - L'A' + L'a') : c; };
    const auto found = std::search(command_line.begin(), command_line.end(), token.begin(), token.end(),
                                   [&](wchar_t a, wchar_t b) { return lower(a) == lower(b); });
    std::wstring name = L"Saved";
    if (found == command_line.end())
    {
        return name;
    }
    auto value = command_line.substr(static_cast<std::size_t>(found - command_line.begin()) + token.size());
    std::wstring_view stops = L" \t\r\n,)";
    if (value.starts_with(L'"'))
    {
        value.remove_prefix(1);
        stops = L"\"";
    }
    value = value.substr(0, value.find_first_of(stops));
    std::wstring suffix;
    for (const wchar_t c : value)
    {
        if (c == L'_' || (c >= L'0' && c <= L'9') || (c >= L'A' && c <= L'Z') || (c >= L'a' && c <= L'z'))
        {
            suffix += c;
        }
    }
    if (!suffix.empty())
    {
        name += L"_" + suffix;
    }
    return name;
}

fs::path default_save_dir()
{
    wchar_t* value = nullptr;
    std::size_t length = 0;
    if (_wdupenv_s(&value, &length, L"LOCALAPPDATA") != 0 || !value)
    {
        return {};
    }
    fs::path dir = fs::path(value) / "GSS2" / saved_dir_name(GetCommandLineW()) / "SaveGames";
    std::free(value);
    return dir;
}

SaveGuard::SaveGuard(fs::path save_dir, fs::path backup_dir)
    : m_save_dir(std::move(save_dir)), m_backup_dir(std::move(backup_dir))
{
}

bool SaveGuard::armed() const
{
    std::error_code ec;
    return fs::exists(marker(), ec);
}

bool SaveGuard::held_by_other_instance() const
{
    if (!armed())
    {
        return false;
    }
    const auto pid = marker_pid(marker());
    return pid && *pid != GetCurrentProcessId() && same_program_running(*pid);
}

SaveGuardResult SaveGuard::arm()
{
    if (armed())
    {
        return {};
    }
    std::error_code ec;
    fs::remove_all(files_dir(), ec); // left over from an arm() that failed halfway
    fs::create_directories(files_dir(), ec);
    if (ec)
    {
        return fail("could not create", files_dir(), ec);
    }
    SaveGuardResult result;
    for (const auto& save : files_in(m_save_dir, true))
    {
        if (!copy_exact(save, files_dir() / save.filename(), ec))
        {
            return fail("could not back up", save, ec);
        }
        ++result.files;
    }
    // Written last: a half-made backup must never count as armed.
    std::ofstream(marker()) << "GSSCoop keeps a copy of your saves here while you are joined to a co-op game.\n"
                            << "pid=" << GetCurrentProcessId() << "\n";
    if (!armed())
    {
        return fail("could not write", marker(), std::make_error_code(std::errc::io_error));
    }
    return result;
}

SaveGuardResult SaveGuard::restore()
{
    if (!armed())
    {
        return {};
    }
    SaveGuardResult result;
    std::error_code ec;
    const fs::path aside = new_set_aside_dir(set_aside_root());
    for (const auto& current : files_in(m_save_dir, true))
    {
        const fs::path backup = files_dir() / current.filename();
        if (fs::exists(backup, ec) && same_file(current, backup))
        {
            continue;
        }
        fs::create_directories(aside, ec);
        fs::rename(current, aside / current.filename(), ec);
        if (ec)
        {
            return fail("could not move aside", current, ec);
        }
        ++result.set_aside;
    }
    fs::create_directories(m_save_dir, ec);
    for (const auto& backup : files_in(files_dir(), false))
    {
        const fs::path target = m_save_dir / backup.filename();
        if (fs::exists(target, ec) && same_file(target, backup))
        {
            continue;
        }
        if (!copy_exact(backup, target, ec))
        {
            return fail("could not put back", target, ec);
        }
        ++result.files;
    }
    fs::remove(marker(), ec);
    if (ec)
    {
        return fail("could not remove", marker(), ec);
    }
    fs::remove_all(files_dir(), ec);
    return result;
}

std::vector<std::string> set_aside_to_remove(const std::vector<std::string>& names, std::size_t keep)
{
    std::vector<std::pair<std::string_view, int>> folders;
    for (const auto& name : names)
    {
        if (const auto n = set_aside_number(name))
        {
            folders.emplace_back(std::string_view(name).substr(0, 15), *n);
        }
    }
    std::vector<std::string> out;
    if (folders.size() <= keep)
    {
        return out;
    }
    std::sort(folders.begin(), folders.end());
    for (std::size_t i = 0; i + keep < folders.size(); ++i)
    {
        const auto& [stamp, n] = folders[i];
        out.push_back(n == 1 ? std::string(stamp) : std::format("{}-{}", stamp, n));
    }
    return out;
}

std::size_t SaveGuard::prune_set_aside(std::size_t keep) const
{
    std::vector<std::string> names;
    std::error_code ec;
    for (fs::directory_iterator it(set_aside_root(), ec), end; !ec && it != end; it.increment(ec))
    {
        std::error_code dir_ec;
        if (it->is_directory(dir_ec))
        {
            names.push_back(it->path().filename().string());
        }
    }
    std::size_t removed = 0;
    for (const auto& name : set_aside_to_remove(names, keep))
    {
        std::error_code remove_ec;
        fs::remove_all(set_aside_root() / name, remove_ec);
        removed += remove_ec ? 0 : 1;
    }
    return removed;
}

bool SaveGuard::changed_since_arm(const fs::path& file) const
{
    std::error_code ec;
    if (!armed() || !fs::is_regular_file(file, ec))
    {
        return false;
    }
    const fs::path backup = files_dir() / file.filename();
    return !fs::exists(backup, ec) || !same_file(file, backup);
}

} // namespace gsscoop::platform
