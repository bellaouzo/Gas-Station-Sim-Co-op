#pragma once
// Mod versions as SemVer 2.0 (https://semver.org), the way releases are tagged: 0.5.0-beta, v0.6.0.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::core
{

struct SemVer
{
    std::uint32_t major{};
    std::uint32_t minor{};
    std::uint32_t patch{};
    std::vector<std::string> pre; // the pre-release identifiers, empty for a release
};

// A leading v and a +build part are allowed; the build part never counts in a comparison.
std::optional<SemVer> parse_semver(std::string_view text);

// Negative, zero or positive by SemVer precedence: 0.5.0-alpha < 0.5.0-beta < 0.5.0-beta.2 < 0.5.0 < 0.5.1.
int compare_semver(const SemVer& a, const SemVer& b);

// a is a later version than b. False when either is not a version.
bool is_newer_version(std::string_view a, std::string_view b);

// The version a release tag names: "v0.5.0-beta" gives "0.5.0-beta". Empty if it names none.
std::string tag_version(std::string_view tag);

} // namespace gsscoop::core
