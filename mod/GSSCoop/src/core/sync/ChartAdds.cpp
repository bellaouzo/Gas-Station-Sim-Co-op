#include "ChartAdds.h"

#include "core/ExportText.h"

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <format>
#include <limits>
#include <set>

namespace gsscoop::core
{
namespace
{

// below half the last digit Unreal writes
constexpr double k_zero = 5e-7;

std::optional<double> number(std::string_view text)
{
    double out = 0.0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), out);
    if (error != std::errc() || end != text.data() + text.size() || !std::isfinite(out))
    {
        return std::nullopt;
    }
    return out;
}

bool whole(std::string_view text)
{
    return text.find_first_of(".eE") == std::string_view::npos;
}

std::optional<std::string> number_text(double v, bool integer)
{
    if (!std::isfinite(v) || std::fabs(v) > std::numeric_limits<std::int32_t>::max())
    {
        return std::nullopt;
    }
    if (std::fabs(v) < k_zero)
    {
        v = 0.0;
    }
    if (integer)
    {
        return std::to_string(std::llround(v));
    }
    return std::format("{:.6f}", v);
}

std::string identity(const TextNode& element)
{
    std::string out;
    for (const TextNode& item : element.items)
    {
        if (!item.group && !is_chart_sum(item.name))
        {
            out += item.name;
            out += '=';
            out += item.atom;
            out += ';';
        }
    }
    return out;
}

// The same map pair (by key) or array element (by its fields other than sums).
template <typename Node> Node* find_same(Node& collection, const TextNode& element)
{
    for (auto& item : collection.items)
    {
        if (element.is_pair() ? item.is_pair() && item.items[0].atom == element.items[0].atom
                              : item.group && !item.is_pair() && identity(item) == identity(element))
        {
            return &item;
        }
    }
    return nullptr;
}

class Differ
{
  public:
    bool bad{};

    // nullopt: nothing in it grew
    std::optional<TextNode> diff(const TextNode& now, const TextNode* before)
    {
        if (!now.group)
        {
            return std::nullopt;
        }
        return now.is_struct() ? diff_struct(now, before) : diff_collection(now, before);
    }

  private:
    std::optional<TextNode> diff_struct(const TextNode& now, const TextNode* before)
    {
        TextNode out{.group = true};
        bool grew = false;
        for (const TextNode& item : now.items)
        {
            const TextNode* old = before ? before->field(item.name) : nullptr;
            if (item.group)
            {
                if (auto sub = diff(item, old && old->group ? old : nullptr))
                {
                    sub->name = item.name;
                    out.items.push_back(std::move(*sub));
                    grew = true;
                }
            }
            else if (is_chart_sum(item.name))
            {
                grew |= add_growth(out, item, old);
            }
            else
            {
                out.items.push_back(item);
            }
        }
        return grew ? std::optional(std::move(out)) : std::nullopt;
    }

    bool add_growth(TextNode& out, const TextNode& item, const TextNode* old)
    {
        const auto v = number(item.atom);
        const auto w = old && !old->group ? number(old->atom) : std::optional(0.0);
        const auto text = v && w ? number_text(*v - *w, whole(item.atom)) : std::nullopt;
        if (!text)
        {
            bad = true;
            return false;
        }
        out.items.push_back(TextNode{.name = item.name, .atom = *text});
        return std::fabs(*v - *w) >= k_zero;
    }

    std::optional<TextNode> diff_collection(const TextNode& now, const TextNode* before)
    {
        TextNode out{.group = true};
        for (const TextNode& element : now.items)
        {
            const TextNode* old = before ? find_same(*before, element) : nullptr;
            if (element.is_pair())
            {
                if (auto sub = diff(element.items[1], old ? &old->items[1] : nullptr))
                {
                    TextNode pair{.group = true};
                    pair.items.push_back(element.items[0]);
                    pair.items.push_back(std::move(*sub));
                    out.items.push_back(std::move(pair));
                }
            }
            else if (auto sub = diff(element, old))
            {
                out.items.push_back(std::move(*sub));
            }
        }
        return out.items.empty() ? std::nullopt : std::optional(std::move(out));
    }
};

bool add_sum(TextNode& into, const TextNode& delta)
{
    const auto d = number(delta.atom);
    const auto v = number(into.atom);
    if (!d || !v || std::fabs(*d) > k_max_chart_add)
    {
        return false;
    }
    const auto text = number_text(*v + *d, whole(into.atom) && whole(delta.atom));
    if (!text)
    {
        return false;
    }
    into.atom = *text;
    return true;
}

// Every sum in a delta is a number in range.
bool sane(const TextNode& delta)
{
    if (!delta.group)
    {
        if (!is_chart_sum(delta.name))
        {
            return true;
        }
        const auto d = number(delta.atom);
        return d && std::fabs(*d) <= k_max_chart_add;
    }
    return std::ranges::all_of(delta.items, sane);
}

bool merge(TextNode& into, const TextNode& delta)
{
    if (!delta.group || !into.group)
    {
        return false;
    }
    if (delta.is_struct())
    {
        for (const TextNode& item : delta.items)
        {
            TextNode* have = into.field(item.name);
            if (!have)
            {
                into.items.push_back(item);
            }
            else if (item.group ? !merge(*have, item) : is_chart_sum(item.name) && !add_sum(*have, item))
            {
                return false;
            }
        }
        return true;
    }
    for (const TextNode& element : delta.items)
    {
        TextNode* have = find_same(into, element);
        if (!have)
        {
            into.items.push_back(element);
        }
        else if (!merge(element.is_pair() ? have->items[1] : *have, element.is_pair() ? element.items[1] : element))
        {
            return false;
        }
    }
    return true;
}

double total_of(const TextNode& entry)
{
    const TextNode* total = entry.field("TotalValue");
    return total && !total->group ? number(total->atom).value_or(0.0) : 0.0;
}

} // namespace

bool is_chart_sum(std::string_view field)
{
    return field == "TotalValue" || field == "Value" || field == "Amount" || field == "TotalAmount";
}

ChartDelta chart_delta(std::string_view before, std::string_view now)
{
    const auto after = parse_export_text(now);
    const auto old = before.empty() ? std::optional<TextNode>() : parse_export_text(before);
    if (!after || !after->group || (!before.empty() && !old))
    {
        return {};
    }
    Differ differ;
    const auto grown = differ.diff(*after, old ? &*old : nullptr);
    if (differ.bad)
    {
        return {};
    }
    ChartDelta out{.ok = true};
    if (grown)
    {
        out.text = write_export_text(*grown);
        out.total = total_of(*grown);
    }
    return out;
}

std::optional<ChartSum> chart_add(std::string_view entry, std::string_view delta)
{
    const auto d = parse_export_text(delta);
    if (!d || !d->is_struct() || !sane(*d))
    {
        return std::nullopt;
    }
    if (entry.empty())
    {
        return ChartSum{write_export_text(*d), total_of(*d)};
    }
    auto into = parse_export_text(entry);
    if (!into || !merge(*into, *d))
    {
        return std::nullopt;
    }
    return ChartSum{write_export_text(*into), total_of(*d)};
}

std::string chart_map_append(std::string_view map_text, std::string_view key, std::string_view entry)
{
    std::string_view body = map_text;
    while (!body.empty() && (body.back() == ' ' || body.back() == '\r' || body.back() == '\n'))
    {
        body.remove_suffix(1);
    }
    const std::string pair = std::format("(\"{}\",{})", key, entry);
    if (body.empty() || body == "()")
    {
        return "(" + pair + ")";
    }
    body.remove_suffix(1); // the closing bracket
    return std::format("{},{})", body, pair);
}

std::vector<EconomyAddMsg> split_chart_add(const std::string& key, std::string_view text)
{
    std::vector<EconomyAddMsg> out;
    for (EconomyDayMsg& part : split_chart_entry(key, text))
    {
        out.push_back({std::move(part.key), part.part, part.last, std::move(part.text)});
    }
    return out;
}

void ChartForward::based(const std::string& key, std::string text, float total)
{
    m_bases[key] = Base{std::move(text), std::bit_cast<std::uint32_t>(total)};
}

const std::string* ChartForward::base(std::string_view key) const
{
    const auto it = m_bases.find(key);
    return it == m_bases.end() ? nullptr : &it->second.text;
}

std::vector<std::string> ChartForward::moved(const ChartScan& local) const
{
    std::vector<std::string> out;
    for (const ChartKey& k : local)
    {
        const auto it = m_bases.find(k.key);
        if (it == m_bases.end() || it->second.total != std::bit_cast<std::uint32_t>(k.total))
        {
            out.push_back(k.key);
        }
    }
    return out;
}

void ChartForward::prune(const ChartScan& local)
{
    std::set<std::string_view> here;
    for (const ChartKey& k : local)
    {
        here.insert(k.key);
    }
    std::erase_if(m_bases, [&](const auto& b) { return !here.contains(b.first); });
}

std::optional<ChartAddInbox::Done> ChartAddInbox::on_part(PlayerId from, const EconomyAddMsg& m)
{
    Building& b = m_building[{from, m.key}];
    if (m.part == 0)
    {
        b = Building{};
    }
    if (b.broken || m.part != b.next)
    {
        b.broken = true;
        return std::nullopt;
    }
    b.text.append(m.text.begin(), m.text.end());
    ++b.next;
    if (!m.last)
    {
        return std::nullopt;
    }
    Done done{m.key, std::move(b.text)};
    m_building.erase({from, m.key});
    return done;
}

void ChartAddInbox::drop(PlayerId player)
{
    std::erase_if(m_building, [&](const auto& b) { return b.first.first == player; });
}

} // namespace gsscoop::core
