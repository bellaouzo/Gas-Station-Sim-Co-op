#include "LogCategories.h"

#include <cctype>
#include <iterator>

namespace gsscoop::core
{
namespace
{

constexpr const char* k_names[] = {"general",   "net",      "entities",    "shelves", "warehouse", "locks",
                                   "customers", "checkout", "fuel",        "items",   "building",  "money",
                                   "mirror",    "delivery", "maintenance", "quests"};
static_assert(std::size(k_names) == static_cast<std::size_t>(LogCat::Count));

struct SubsystemCat
{
    std::string_view subsystem;
    LogCat cat;
};

// Subsystems whose name is not their category's
constexpr SubsystemCat k_subsystems[] = {
    {"session", LogCat::Net},          {"steam", LogCat::Net},
    {"hooks", LogCat::Entities},       {"probe", LogCat::Entities},
    {"nozzle", LogCat::Locks},         {"suppress", LogCat::Customers},
    {"trunks", LogCat::Customers},     {"tanker", LogCat::Fuel},
    {"placing", LogCat::Building},     {"walls", LogCat::Building},
    {"doors", LogCat::Building},       {"time", LogCat::Money},
    {"forward", LogCat::Mirror},       {"events", LogCat::Mirror},
    {"bins", LogCat::Maintenance},     {"litter", LogCat::Maintenance},
    {"register", LogCat::Maintenance}, {"mail", LogCat::Quests},
    {"workers", LogCat::Customers},    {"carwash", LogCat::Maintenance},
    {"unlocks", LogCat::Quests},       {"vehicles", LogCat::Customers},
    {"loan", LogCat::Money},
};

bool same_text(std::string_view a, std::string_view b)
{
    if (a.size() != b.size())
    {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
        {
            return false;
        }
    }
    return true;
}

bool is_separator(char c)
{
    return c == ',' || c == ';' || c == ' ' || c == '\t';
}

} // namespace

const char* log_cat_name(LogCat cat)
{
    const auto i = static_cast<std::size_t>(cat);
    return i < std::size(k_names) ? k_names[i] : "?";
}

LogSetting parse_log_setting(std::string_view text)
{
    LogSetting out;
    std::size_t i = 0;
    while (i < text.size())
    {
        while (i < text.size() && is_separator(text[i]))
        {
            ++i;
        }
        std::size_t end = i;
        while (end < text.size() && !is_separator(text[end]))
        {
            ++end;
        }
        const std::string_view word = text.substr(i, end - i);
        i = end;
        if (word.empty())
        {
            continue;
        }
        bool known = false;
        for (const char* on : {"on", "yes", "true", "1", "all"})
        {
            known = known || same_text(word, on);
        }
        if (known)
        {
            out.mask = k_log_all;
            continue;
        }
        for (const char* off : {"off", "no", "false", "0", "none"})
        {
            known = known || same_text(word, off);
        }
        for (std::size_t c = 0; c < std::size(k_names) && !known; ++c)
        {
            if (same_text(word, k_names[c]))
            {
                out.mask |= log_bit(static_cast<LogCat>(c));
                known = true;
            }
        }
        if (!known)
        {
            out.unknown.emplace_back(word);
        }
    }
    return out;
}

std::string log_setting_text(LogMask mask)
{
    mask &= k_log_all;
    if (mask == k_log_none)
    {
        return "off";
    }
    if (mask == k_log_all)
    {
        return "all";
    }
    std::string out;
    for (std::size_t c = 0; c < std::size(k_names); ++c)
    {
        if (mask & log_bit(static_cast<LogCat>(c)))
        {
            out += out.empty() ? "" : ",";
            out += k_names[c];
        }
    }
    return out;
}

LogCat log_cat_of(std::string_view subsystem)
{
    for (std::size_t c = 0; c < std::size(k_names); ++c)
    {
        if (subsystem == k_names[c])
        {
            return static_cast<LogCat>(c);
        }
    }
    for (const auto& entry : k_subsystems)
    {
        if (subsystem == entry.subsystem)
        {
            return entry.cat;
        }
    }
    return LogCat::General;
}

} // namespace gsscoop::core
