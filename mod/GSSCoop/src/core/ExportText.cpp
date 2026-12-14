#include "ExportText.h"

#include <algorithm>
#include <cctype>

namespace gsscoop::core
{
namespace
{

bool is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

bool is_name_char(char c)
{
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
}

class Parser
{
  public:
    explicit Parser(std::string_view text) : m_text(text) {}

    std::optional<TextNode> parse()
    {
        TextNode node;
        if (!value(node, 0))
        {
            return std::nullopt;
        }
        skip_space();
        if (m_at != m_text.size())
        {
            return std::nullopt;
        }
        return node;
    }

  private:
    char peek() const { return m_at < m_text.size() ? m_text[m_at] : '\0'; }
    bool done() const { return m_at >= m_text.size(); }

    void skip_space()
    {
        while (!done() && is_space(m_text[m_at]))
        {
            ++m_at;
        }
    }

    bool value(TextNode& node, int depth)
    {
        skip_space();
        if (peek() == '(')
        {
            return group(node, depth + 1);
        }
        return atom(node.atom);
    }

    bool group(TextNode& node, int depth)
    {
        if (depth > k_max_text_depth)
        {
            return false;
        }
        node.group = true;
        ++m_at;
        skip_space();
        if (peek() == ')')
        {
            ++m_at;
            return true;
        }
        while (true)
        {
            TextNode& item = node.items.emplace_back();
            item.name = field_name();
            if (!value(item, depth))
            {
                return false;
            }
            skip_space();
            const char c = peek();
            ++m_at;
            if (c == ')')
            {
                return true;
            }
            if (c != ',')
            {
                return false;
            }
        }
    }

    // "Name=" at the start of an item, or nothing
    std::string field_name()
    {
        skip_space();
        std::size_t end = m_at;
        while (end < m_text.size() && is_name_char(m_text[end]))
        {
            ++end;
        }
        std::size_t eq = end;
        while (eq < m_text.size() && is_space(m_text[eq]))
        {
            ++eq;
        }
        if (end == m_at || eq >= m_text.size() || m_text[eq] != '=')
        {
            return {};
        }
        std::string name(m_text.substr(m_at, end - m_at));
        m_at = eq + 1;
        return name;
    }

    bool quoted(std::string& out)
    {
        out += m_text[m_at++];
        while (!done())
        {
            const char c = m_text[m_at++];
            out += c;
            if (c == '\\' && !done())
            {
                out += m_text[m_at++];
            }
            else if (c == '"')
            {
                return true;
            }
        }
        return false;
    }

    // Up to the next , or ) outside brackets; NSLOCTEXT("a", "b", "c") stays one atom.
    bool atom(std::string& out)
    {
        int depth = 0;
        while (!done())
        {
            const char c = m_text[m_at];
            if (c == '"')
            {
                if (!quoted(out))
                {
                    return false;
                }
                continue;
            }
            if (depth == 0 && (c == ',' || c == ')'))
            {
                break;
            }
            if (c == '(' && ++depth > k_max_text_depth)
            {
                return false;
            }
            if (c == ')')
            {
                --depth;
            }
            out += c;
            ++m_at;
        }
        while (!out.empty() && is_space(out.back()))
        {
            out.pop_back();
        }
        return depth == 0;
    }

    std::string_view m_text;
    std::size_t m_at{};
};

void write(const TextNode& node, std::string& out)
{
    if (!node.name.empty())
    {
        out += node.name;
        out += '=';
    }
    if (!node.group)
    {
        out += node.atom;
        return;
    }
    out += '(';
    for (std::size_t i = 0; i < node.items.size(); ++i)
    {
        if (i > 0)
        {
            out += ',';
        }
        write(node.items[i], out);
    }
    out += ')';
}

} // namespace

bool TextNode::is_struct() const
{
    return group && !items.empty() && std::ranges::all_of(items, [](const TextNode& i) { return !i.name.empty(); });
}

bool TextNode::is_pair() const
{
    return group && items.size() == 2 && items[0].name.empty() && items[1].name.empty() && !items[0].group;
}

TextNode* TextNode::field(std::string_view field_name)
{
    const auto it = std::ranges::find(items, field_name, &TextNode::name);
    return it == items.end() ? nullptr : &*it;
}

const TextNode* TextNode::field(std::string_view field_name) const
{
    const auto it = std::ranges::find(items, field_name, &TextNode::name);
    return it == items.end() ? nullptr : &*it;
}

std::optional<TextNode> parse_export_text(std::string_view text)
{
    return Parser(text).parse();
}

std::string write_export_text(const TextNode& node)
{
    std::string out;
    write(node, out);
    return out;
}

} // namespace gsscoop::core
