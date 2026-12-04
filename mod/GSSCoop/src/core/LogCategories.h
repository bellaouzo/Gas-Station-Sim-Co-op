#pragma once
// [Debug] ExtraLogging: on, off, or a list of the parts to log in detail, such as "shelves,locks".
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::core
{

enum class LogCat : std::uint8_t
{
    General, // every subsystem not listed below
    Net,
    Entities,
    Shelves,
    Warehouse,
    Locks,
    Customers,
    Checkout,
    Fuel,
    Items,
    Building,
    Money,
    Mirror,
    Delivery,
    Maintenance,
    Quests,
    Count,
};

using LogMask = std::uint32_t;
inline constexpr LogMask k_log_none = 0;
inline constexpr LogMask k_log_all = (LogMask{1} << static_cast<int>(LogCat::Count)) - 1;

constexpr LogMask log_bit(LogCat cat)
{
    return LogMask{1} << static_cast<int>(cat);
}

const char* log_cat_name(LogCat cat);

struct LogSetting
{
    LogMask mask{k_log_none};
    std::vector<std::string> unknown; // names in the list that are not a category
};

LogSetting parse_log_setting(std::string_view text);
// "off", "all", or the names in the mask, comma separated
std::string log_setting_text(LogMask mask);
// The category a log line's subsystem ("shelves", "session", ...) belongs to.
LogCat log_cat_of(std::string_view subsystem);

} // namespace gsscoop::core
