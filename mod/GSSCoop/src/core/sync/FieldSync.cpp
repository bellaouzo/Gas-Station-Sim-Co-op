#include "FieldSync.h"

#include <algorithm>

namespace gsscoop::core
{

Bytes text_bytes(std::string_view text)
{
    return Bytes(text.begin(), text.end());
}

std::string bytes_text(const Bytes& bytes)
{
    return std::string(bytes.begin(), bytes.end());
}

std::vector<std::string_view> split_names(std::string_view list)
{
    std::vector<std::string_view> out;
    while (!list.empty())
    {
        const auto comma = list.find(',');
        std::string_view name = list.substr(0, comma);
        list = comma == std::string_view::npos ? std::string_view{} : list.substr(comma + 1);
        while (!name.empty() && name.front() == ' ')
        {
            name.remove_prefix(1);
        }
        while (!name.empty() && name.back() == ' ')
        {
            name.remove_suffix(1);
        }
        if (!name.empty())
        {
            out.push_back(name);
        }
    }
    return out;
}

bool FieldSync::due(std::uint16_t entry, double now, double period)
{
    auto it = m_next.find(entry);
    if (it != m_next.end() && now < it->second)
    {
        return false;
    }
    m_next[entry] = now + period;
    return true;
}

std::vector<TextValue> FieldSync::changed(std::uint16_t entry, NetId entity,
                                          const std::vector<std::optional<std::string>>& texts,
                                          std::vector<std::uint8_t>* too_long)
{
    std::vector<TextValue> out;
    Values& sent = m_sent[{entry, entity}];
    const std::size_t count = std::min<std::size_t>(texts.size(), 255); // a message lists at most 255
    for (std::size_t i = 0; i < count; ++i)
    {
        if (!texts[i])
        {
            continue;
        }
        const auto index = static_cast<std::uint8_t>(i);
        if (texts[i]->size() > k_max_mirror_text)
        {
            if (too_long)
            {
                too_long->push_back(index);
            }
            continue;
        }
        Bytes bytes = text_bytes(*texts[i]);
        auto it = sent.find(index);
        if (it != sent.end() && it->second == bytes)
        {
            continue;
        }
        sent[index] = bytes;
        out.push_back(TextValue{index, std::move(bytes)});
    }
    return out;
}

void FieldSync::prune(std::uint16_t entry, const std::vector<NetId>& live)
{
    std::erase_if(m_sent, [&](const auto& item) {
        return item.first.first == entry && std::find(live.begin(), live.end(), item.first.second) == live.end();
    });
}

FieldValuesMsg FieldSync::to_msg(const Key& key, const Values& values)
{
    FieldValuesMsg msg{key.first, key.second, {}};
    for (const auto& [index, text] : values)
    {
        msg.values.push_back(TextValue{index, text});
    }
    return msg;
}

std::vector<FieldValuesMsg> FieldSync::snapshot() const
{
    std::vector<FieldValuesMsg> out;
    for (const auto& [key, values] : m_sent)
    {
        if (!values.empty())
        {
            out.push_back(to_msg(key, values));
        }
    }
    return out;
}

void FieldSync::hold(const FieldValuesMsg& msg)
{
    Values& held = m_held[{msg.entry, msg.entity}];
    for (const auto& value : msg.values)
    {
        held[value.index] = value.text;
    }
}

std::vector<FieldValuesMsg> FieldSync::take_held()
{
    std::vector<FieldValuesMsg> out;
    for (const auto& [key, values] : m_held)
    {
        out.push_back(to_msg(key, values));
    }
    m_held.clear();
    return out;
}

void FieldSync::applied(const FieldValuesMsg& msg)
{
    Values& kept = m_applied[{msg.entry, msg.entity}];
    for (const auto& value : msg.values)
    {
        kept[value.index] = value.text;
    }
}

std::vector<FieldValuesMsg> FieldSync::host_values() const
{
    std::vector<FieldValuesMsg> out;
    for (const auto& [key, values] : m_applied)
    {
        out.push_back(to_msg(key, values));
    }
    return out;
}

void FieldSync::clear()
{
    m_next.clear();
    m_sent.clear();
    m_held.clear();
    m_applied.clear();
}

} // namespace gsscoop::core
