#include "Json.h"

#include <charconv>

namespace gsscoop::core
{
namespace
{

class Parser
{
  public:
    Parser(std::string_view text, std::size_t max_depth) : m_text(text), m_max_depth(max_depth) {}

    std::optional<JsonValue> document()
    {
        JsonValue v;
        if (!value(v, 0))
        {
            return std::nullopt;
        }
        skip_space();
        if (m_pos != m_text.size())
        {
            return std::nullopt;
        }
        return v;
    }

  private:
    void skip_space()
    {
        while (m_pos < m_text.size() &&
               (m_text[m_pos] == ' ' || m_text[m_pos] == '\t' || m_text[m_pos] == '\n' || m_text[m_pos] == '\r'))
        {
            ++m_pos;
        }
    }

    bool literal(std::string_view word)
    {
        if (m_text.substr(m_pos, word.size()) != word)
        {
            return false;
        }
        m_pos += word.size();
        return true;
    }

    bool value(JsonValue& out, std::size_t depth)
    {
        skip_space();
        if (m_pos >= m_text.size() || depth > m_max_depth)
        {
            return false;
        }
        switch (m_text[m_pos])
        {
        case '{':
            out.kind = JsonValue::Kind::Object;
            return object(out, depth);
        case '[':
            out.kind = JsonValue::Kind::Array;
            return array(out, depth);
        case '"':
            out.kind = JsonValue::Kind::String;
            return string(out.text);
        case 't':
            out.kind = JsonValue::Kind::Bool;
            out.boolean = true;
            return literal("true");
        case 'f':
            out.kind = JsonValue::Kind::Bool;
            return literal("false");
        case 'n':
            return literal("null");
        default:
            out.kind = JsonValue::Kind::Number;
            return number(out.text);
        }
    }

    bool object(JsonValue& out, std::size_t depth)
    {
        ++m_pos;
        skip_space();
        if (m_pos < m_text.size() && m_text[m_pos] == '}')
        {
            ++m_pos;
            return true;
        }
        while (true)
        {
            skip_space();
            std::string key;
            if (m_pos >= m_text.size() || m_text[m_pos] != '"' || !string(key))
            {
                return false;
            }
            skip_space();
            if (m_pos >= m_text.size() || m_text[m_pos] != ':')
            {
                return false;
            }
            ++m_pos;
            JsonValue member;
            if (!value(member, depth + 1))
            {
                return false;
            }
            out.members.emplace_back(std::move(key), std::move(member));
            if (!next_or_end('}'))
            {
                return false;
            }
            if (m_text[m_pos - 1] == '}')
            {
                return true;
            }
        }
    }

    bool array(JsonValue& out, std::size_t depth)
    {
        ++m_pos;
        skip_space();
        if (m_pos < m_text.size() && m_text[m_pos] == ']')
        {
            ++m_pos;
            return true;
        }
        while (true)
        {
            JsonValue item;
            if (!value(item, depth + 1))
            {
                return false;
            }
            out.items.push_back(std::move(item));
            if (!next_or_end(']'))
            {
                return false;
            }
            if (m_text[m_pos - 1] == ']')
            {
                return true;
            }
        }
    }

    // Takes a ',' or the closing character.
    bool next_or_end(char close)
    {
        skip_space();
        if (m_pos < m_text.size() && (m_text[m_pos] == ',' || m_text[m_pos] == close))
        {
            ++m_pos;
            return true;
        }
        return false;
    }

    bool number(std::string& out)
    {
        const std::size_t start = m_pos;
        if (m_pos < m_text.size() && m_text[m_pos] == '-')
        {
            ++m_pos;
        }
        if (!digits(true))
        {
            return false;
        }
        if (m_pos < m_text.size() && m_text[m_pos] == '.')
        {
            ++m_pos;
            if (!digits(false))
            {
                return false;
            }
        }
        if (m_pos < m_text.size() && (m_text[m_pos] == 'e' || m_text[m_pos] == 'E'))
        {
            ++m_pos;
            if (m_pos < m_text.size() && (m_text[m_pos] == '+' || m_text[m_pos] == '-'))
            {
                ++m_pos;
            }
            if (!digits(false))
            {
                return false;
            }
        }
        out.assign(m_text.substr(start, m_pos - start));
        return true;
    }

    bool digits(bool integer_part)
    {
        const std::size_t start = m_pos;
        while (m_pos < m_text.size() && m_text[m_pos] >= '0' && m_text[m_pos] <= '9')
        {
            ++m_pos;
        }
        const std::size_t count = m_pos - start;
        return count > 0 && !(integer_part && count > 1 && m_text[start] == '0');
    }

    bool hex4(std::uint32_t& out)
    {
        if (m_pos + 4 > m_text.size())
        {
            return false;
        }
        out = 0;
        for (int i = 0; i < 4; ++i)
        {
            const char c = m_text[m_pos++];
            out <<= 4;
            if (c >= '0' && c <= '9')
            {
                out |= static_cast<std::uint32_t>(c - '0');
            }
            else if (c >= 'a' && c <= 'f')
            {
                out |= static_cast<std::uint32_t>(c - 'a' + 10);
            }
            else if (c >= 'A' && c <= 'F')
            {
                out |= static_cast<std::uint32_t>(c - 'A' + 10);
            }
            else
            {
                return false;
            }
        }
        return true;
    }

    static void append_utf8(std::string& out, std::uint32_t cp)
    {
        if (cp < 0x80)
        {
            out += static_cast<char>(cp);
        }
        else if (cp < 0x800)
        {
            out += static_cast<char>(0xC0 | (cp >> 6));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
        else if (cp < 0x10000)
        {
            out += static_cast<char>(0xE0 | (cp >> 12));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
        else
        {
            out += static_cast<char>(0xF0 | (cp >> 18));
            out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }

    bool escape(std::string& out)
    {
        if (m_pos >= m_text.size())
        {
            return false;
        }
        const char c = m_text[m_pos++];
        switch (c)
        {
        case '"':
        case '\\':
        case '/':
            out += c;
            return true;
        case 'b':
            out += '\b';
            return true;
        case 'f':
            out += '\f';
            return true;
        case 'n':
            out += '\n';
            return true;
        case 'r':
            out += '\r';
            return true;
        case 't':
            out += '\t';
            return true;
        case 'u':
            return unicode(out);
        default:
            return false;
        }
    }

    bool unicode(std::string& out)
    {
        std::uint32_t cp{};
        if (!hex4(cp))
        {
            return false;
        }
        if (cp >= 0xD800 && cp <= 0xDBFF)
        {
            std::uint32_t low{};
            if (m_text.substr(m_pos, 2) != "\\u")
            {
                return false;
            }
            m_pos += 2;
            if (!hex4(low) || low < 0xDC00 || low > 0xDFFF)
            {
                return false;
            }
            cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
        }
        else if (cp >= 0xDC00 && cp <= 0xDFFF)
        {
            return false;
        }
        append_utf8(out, cp);
        return true;
    }

    bool string(std::string& out)
    {
        ++m_pos; // the opening quote
        while (m_pos < m_text.size())
        {
            const char c = m_text[m_pos++];
            if (c == '"')
            {
                return true;
            }
            if (static_cast<unsigned char>(c) < 0x20)
            {
                return false;
            }
            if (c != '\\')
            {
                out += c;
            }
            else if (!escape(out))
            {
                return false;
            }
        }
        return false;
    }

    std::string_view m_text;
    std::size_t m_pos{};
    std::size_t m_max_depth;
};

} // namespace

const JsonValue* JsonValue::find(std::string_view key) const
{
    for (const auto& [name, value] : members)
    {
        if (name == key)
        {
            return &value;
        }
    }
    return nullptr;
}

std::string JsonValue::string_at(std::string_view key) const
{
    const JsonValue* v = find(key);
    return v && v->kind == Kind::String ? v->text : std::string{};
}

bool JsonValue::bool_at(std::string_view key) const
{
    const JsonValue* v = find(key);
    return v && v->kind == Kind::Bool && v->boolean;
}

std::optional<std::uint64_t> JsonValue::count_at(std::string_view key) const
{
    const JsonValue* v = find(key);
    if (!v || v->kind != Kind::Number)
    {
        return std::nullopt;
    }
    std::uint64_t n{};
    const char* end = v->text.data() + v->text.size();
    const auto [at, ec] = std::from_chars(v->text.data(), end, n);
    if (ec != std::errc{} || at != end)
    {
        return std::nullopt;
    }
    return n;
}

std::optional<JsonValue> parse_json(std::string_view text, std::size_t max_depth)
{
    return Parser(text, max_depth).document();
}

} // namespace gsscoop::core
