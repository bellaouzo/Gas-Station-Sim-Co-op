#include "TraceText.h"

namespace gsstracer
{

std::string narrow(std::wstring_view text)
{
    std::string out;
    out.reserve(text.size());
    for (const wchar_t ch : text)
    {
        out.push_back(ch < 128 ? static_cast<char>(ch) : '?');
    }
    return out;
}

std::string clip(std::string_view text, std::size_t max_chars)
{
    std::string out;
    out.reserve(text.size());
    for (const char ch : text)
    {
        out.push_back(ch == '\r' || ch == '\n' || ch == '\t' ? ' ' : ch);
    }
    if (max_chars > 0 && out.size() > max_chars)
    {
        out.resize(max_chars > 3 ? max_chars - 3 : 0);
        out += "...";
    }
    return out;
}

} // namespace gsstracer
