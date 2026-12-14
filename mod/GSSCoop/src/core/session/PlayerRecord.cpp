#include "PlayerRecord.h"

#include "core/Bytes.h"
#include "core/Hash.h"

#include <algorithm>
#include <charconv>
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

// The first word of text, taken off it.
std::string_view next_word(std::string_view& text)
{
    text = trim(text);
    const auto space = text.find(' ');
    const std::string_view word = text.substr(0, space);
    text = space == std::string_view::npos ? std::string_view{} : text.substr(space + 1);
    return word;
}

std::optional<Pose> parse_pose(std::string_view text)
{
    float v[6]{};
    for (float& f : v)
    {
        if (!parse_number(next_word(text), f))
        {
            return std::nullopt;
        }
    }
    const Pose pose{{v[0], v[1], v[2]}, {v[3], v[4], v[5]}, {}};
    if (!trim(text).empty() || !plausible_pos(pose.pos) || !finite_rot(pose.rot))
    {
        return std::nullopt;
    }
    return pose;
}

// "/Game/Cards/X.X_C 2"; the class has no spaces.
std::optional<TrunkItem> parse_card(std::string_view text)
{
    TrunkItem card;
    card.item_class = std::string(next_word(text));
    if (!parse_number(next_word(text), card.amount) || !trim(text).empty() || !card.valid())
    {
        return std::nullopt;
    }
    return card;
}

void read_line(PlayerRecord& r, std::string_view key, std::string_view value)
{
    if (key == "name")
    {
        r.name = value;
    }
    else if (key == "pose")
    {
        r.pose = parse_pose(value);
    }
    else if (key == "held" && !value.empty())
    {
        r.held_tool = value;
    }
    else if (key == "tool" && !value.empty() && std::find(r.tools.begin(), r.tools.end(), value) == r.tools.end())
    {
        r.tools.emplace_back(value);
    }
    else if (float fuel = 0.f; key == "can_fuel" && parse_number(value, fuel) && plausible_can_fuel(fuel))
    {
        r.can_fuel = fuel;
    }
    else if (key == "card")
    {
        if (const auto card = parse_card(value))
        {
            r.add_cards({*card});
        }
    }
}

std::string one_line(std::string text)
{
    std::replace_if(text.begin(), text.end(), [](char c) { return c == '\r' || c == '\n'; }, ' ');
    return text;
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

void PlayerRecord::add_cards(const std::vector<TrunkItem>& looted)
{
    for (const auto& card : looted)
    {
        const auto it = std::find_if(cards.begin(), cards.end(),
                                     [&](const TrunkItem& c) { return c.item_class == card.item_class; });
        if (it == cards.end())
        {
            cards.push_back(card);
        }
        else
        {
            it->amount += card.amount;
        }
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

void PlayerBook::load(std::vector<PlayerRecord> records)
{
    m_records.clear();
    for (auto& r : records)
    {
        r.items.clear();
        m_records[r.key] = std::move(r);
    }
}

std::string format_records(const PlayerBook& book)
{
    std::string out = "# GSSCoop player records for the save of the same name\n";
    for (const auto& [key, r] : book.records())
    {
        out += std::format("\n[player {}]\nname={}\n", key, one_line(r.name));
        if (r.pose)
        {
            const Pose& p = *r.pose;
            out +=
                std::format("pose={} {} {} {} {} {}\n", p.pos.x, p.pos.y, p.pos.z, p.rot.pitch, p.rot.yaw, p.rot.roll);
        }
        if (!r.held_tool.empty())
        {
            out += std::format("held={}\n", one_line(r.held_tool));
        }
        for (const auto& tool : r.tools)
        {
            out += std::format("tool={}\n", one_line(tool));
        }
        for (const auto& card : r.cards)
        {
            out += std::format("card={} {}\n", one_line(card.item_class), card.amount);
        }
        if (r.can_fuel)
        {
            out += std::format("can_fuel={}\n", *r.can_fuel);
        }
    }
    return out;
}

std::vector<PlayerRecord> parse_records(std::string_view text)
{
    std::vector<PlayerRecord> out;
    PlayerRecord* current = nullptr;
    while (!text.empty())
    {
        const auto end = text.find('\n');
        const std::string_view line = trim(text.substr(0, end));
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        std::uint64_t key = 0;
        if (line.starts_with("[player ") && line.ends_with(']'))
        {
            const bool ok = parse_number(line.substr(8, line.size() - 9), key) && key != 0;
            current = ok ? &out.emplace_back() : nullptr;
            if (current)
            {
                current->key = key;
            }
            continue;
        }
        const auto eq = line.find('=');
        if (current && !line.starts_with('#') && eq != std::string_view::npos)
        {
            read_line(*current, trim(line.substr(0, eq)), trim(line.substr(eq + 1)));
        }
    }
    return out;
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
    msg.cards = record.cards;
    msg.has_can_fuel = record.can_fuel.has_value();
    msg.can_fuel = record.can_fuel.value_or(0.f);
    return msg;
}

bool restores_nothing(const PlayerRestoreMsg& msg)
{
    return !msg.has_pose && msg.held_tool.empty() && msg.tools.empty() && msg.items.empty() && msg.cards.empty() &&
           !msg.has_can_fuel;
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
    if (!msg.cards.empty())
    {
        std::size_t total = 0;
        for (const auto& card : msg.cards)
        {
            total += static_cast<std::size_t>(card.amount);
        }
        parts.push_back(count_of(total, "trunk card", "trunk cards"));
    }
    if (!msg.held_tool.empty())
    {
        parts.push_back(std::format("the {} it held", short_class(msg.held_tool)));
    }
    if (msg.has_can_fuel)
    {
        parts.push_back(std::format("{:.1f} fuel in its jerry can", msg.can_fuel));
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

Bytes encode_can_fuel(float fuel)
{
    ByteWriter w;
    w.f32(fuel);
    return w.take();
}

std::optional<float> decode_can_fuel(std::span<const std::uint8_t> data)
{
    ByteReader r(data);
    const float fuel = r.f32();
    if (!r.ok() || !r.at_end() || !plausible_can_fuel(fuel))
    {
        return std::nullopt;
    }
    return fuel;
}

} // namespace gsscoop::core
