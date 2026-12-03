#pragma once
// One log file per game instance in Mods/GSSCoop/logs, named by role and start time, so two instances
// on one PC and a relaunch don't overwrite each other's log. The newest few are kept.
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <string>
#include <string_view>

namespace gsscoop::platform
{

// Letters and digits of GSSCOOP_ROLE, so it is safe in a file name. Empty when it has none.
std::string clean_role(std::string_view role);

// gsscoop-host-20261203-141502.log, or gsscoop-pid1234-20261203-141502.log without a role.
std::string log_file_name(std::string_view role, std::uint32_t pid, const std::tm& started);

// Deletes the oldest gsscoop-*.log files in dir past the newest `keep`. Files another instance still
// has open can't be deleted and are left. Never throws.
void prune_logs(const std::filesystem::path& dir, std::size_t keep);

} // namespace gsscoop::platform
