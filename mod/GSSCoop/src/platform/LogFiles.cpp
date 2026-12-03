#include "LogFiles.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <vector>

namespace gsscoop::platform
{

std::string clean_role(std::string_view role)
{
    std::string out;
    for (const char c : role)
    {
        if (std::isalnum(static_cast<unsigned char>(c)))
        {
            out.push_back(c);
        }
    }
    return out;
}

std::string log_file_name(std::string_view role, std::uint32_t pid, const std::tm& started)
{
    const std::string who = clean_role(role);
    char stamp[32];
    std::snprintf(stamp, sizeof stamp, "%04d%02d%02d-%02d%02d%02d", started.tm_year + 1900, started.tm_mon + 1,
                  started.tm_mday, started.tm_hour, started.tm_min, started.tm_sec);
    return "gsscoop-" + (who.empty() ? "pid" + std::to_string(pid) : who) + "-" + stamp + ".log";
}

void prune_logs(const std::filesystem::path& dir, std::size_t keep)
{
    namespace fs = std::filesystem;
    struct Entry
    {
        fs::path path;
        fs::file_time_type time;
    };
    std::vector<Entry> logs;
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
    {
        const std::string name = it->path().filename().string();
        if (!name.starts_with("gsscoop-") || !name.ends_with(".log"))
        {
            continue;
        }
        std::error_code time_ec;
        const auto time = it->last_write_time(time_ec);
        if (!time_ec)
        {
            logs.push_back({it->path(), time});
        }
    }
    if (logs.size() <= keep)
    {
        return;
    }
    std::sort(logs.begin(), logs.end(), [](const Entry& a, const Entry& b) { return a.time > b.time; });
    for (std::size_t i = keep; i < logs.size(); ++i)
    {
        std::error_code remove_ec;
        fs::remove(logs[i].path, remove_ec);
    }
}

} // namespace gsscoop::platform
