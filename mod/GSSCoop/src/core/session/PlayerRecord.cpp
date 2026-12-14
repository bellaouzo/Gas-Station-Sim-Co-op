#include "PlayerRecord.h"

#include "core/Hash.h"

#include <algorithm>
#include <format>
#include <utility>

namespace gsscoop::core
{
namespace
{

std::string join_list(const std::vector<std::string>& parts)
{
    std::string out;
    for (std::size_t i = 0; i < parts.size(); ++i)
    {
        if (i > 0)
        {
            out += i + 1 == parts.size() ? " and " : ", ";
        }
        out += parts[i];
    }
    return out;
}

std::string count_of(std::size_t n, const char* one, const char* many)
{
    return std::format("{} {}", n, n == 1 ? one : many);
}

} // namespace

std::uint64_t player_key(std::uint64_t steam_id, std::string_view name)
{
    if (steam_id != 0)
    {
        return steam_id;
    }
    // The top bit is never set in a Steam id, so a name key can't match one.
    return Fnv1a().add("player:").add(name).value() | (1ull << 63);
}

std::string short_class(std::string_view path)
{
    const auto dot = path.rfind('.');
    const auto slash = path.rfind('/');
    if (dot != std::string_view::npos)
    {
        return std::string(path.substr(dot + 1));
    }
    return std::string(slash == std::string_view::npos ? path : path.substr(slash + 1));
}

void PlayerRecord::hold_tool(const std::string& tool)
{
    held_tool = tool;
    if (!tool.empty() && std::find(tools.begin(), tools.end(), tool) == tools.end())
    {
        tools.push_back(tool);
    }
}

PlayerRecord& PlayerBook::at(std::uint64_t key, const std::string& name)
{
    PlayerRecord& r = m_records[key];
    r.key = key;
    r.name = name;
    return r;
}

const PlayerRecord* PlayerBook::find(std::uint64_t key) const
{
    const auto it = m_records.find(key);
    return it == m_records.end() ? nullptr : &it->second;
}

PlayerRecord* PlayerBook::find(std::uint64_t key)
{
    const auto it = m_records.find(key);
    return it == m_records.end() ? nullptr : &it->second;
}

void PlayerBook::end_session()
{
    for (auto& [key, r] : m_records)
    {
        r.items.clear();
    }
}

PlayerRestoreMsg restore_msg(const PlayerRecord& record, bool rejoined, std::vector<NetId> items)
{
    PlayerRestoreMsg msg;
    msg.rejoined = rejoined;
    if (record.pose)
    {
        msg.has_pose = true;
        msg.pos = record.pose->pos;
        msg.rot = record.pose->rot;
    }
    msg.held_tool = record.held_tool;
    msg.tools = record.tools;
    msg.items = std::move(items);
    return msg;
}

bool restores_nothing(const PlayerRestoreMsg& msg)
{
    return !msg.has_pose && msg.held_tool.empty() && msg.tools.empty() && msg.items.empty();
}

std::string describe_restore(PlayerId id, const std::string& name, const PlayerRestoreMsg& msg,
                             const std::vector<std::string>& item_classes)
{
    std::vector<std::string> parts;
    if (msg.has_pose)
    {
        parts.push_back("its spot");
    }
    if (!msg.tools.empty())
    {
        parts.push_back(count_of(msg.tools.size(), "tool", "tools"));
    }
    if (!msg.held_tool.empty())
    {
        parts.push_back(std::format("the {} it held", short_class(msg.held_tool)));
    }
    for (const auto& item : item_classes)
    {
        parts.push_back(std::format("the {} it held", short_class(item)));
    }
    if (parts.empty())
    {
        parts.push_back("nothing");
    }
    return std::format("player {} '{}' gets back {}{}", id, name, join_list(parts),
                       msg.rejoined ? "" : " from an earlier visit to this world");
}

} // namespace gsscoop::core
