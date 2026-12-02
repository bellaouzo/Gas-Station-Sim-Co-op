#pragma once
// Text helpers for trace lines. No UE4SS in here so it can be unit-tested.
#include <cstddef>
#include <string>
#include <string_view>

namespace gsstracer
{

// Non-ASCII characters become '?'.
std::string narrow(std::wstring_view text);

// Folds the text onto one line and cuts it to max_chars, ending in "..." when cut. 0 = no limit.
std::string clip(std::string_view text, std::size_t max_chars);

} // namespace gsstracer
