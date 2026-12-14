#pragma once
// Which files of a release zip an in-game update copies. The zip holds a whole Win64 folder (UE4SS, Steam,
// mods.txt and GSSCoop); only GSSCoop's own program files are taken. Settings, keys, logs and worlds are
// never in the zip's GSSCoop folder, and a name that would reach them is refused anyway.
#include "ZipReader.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gsscoop::core
{

inline constexpr std::uint64_t k_max_update_bytes = 128ull * 1024 * 1024;

// The file's path under Mods/GSSCoop for an entry under ue4ss/Mods/GSSCoop/ (any folder above ue4ss), or
// nullopt. Allowed: anything under dlls/ and ui/, and loose files at the top. Never config/, logs/, an
// .ini, a hidden name, or a part that is empty, "." or "..".
std::optional<std::string> mod_file_path(std::string_view zip_name);

// ue4ss/UE4SS.dll, under any folder.
bool is_ue4ss_dll(std::string_view zip_name);

struct UpdatePlan
{
    std::vector<std::pair<std::size_t, std::string>> files; // zip entry index, path under Mods/GSSCoop
    std::optional<std::size_t> ue4ss_dll;                   // to compare with the UE4SS.dll already installed
    std::string problem;                                    // empty when the zip can be installed
};

UpdatePlan plan_update(const std::vector<ZipEntry>& entries);

// release.txt, written by package.ps1 into the release's GSSCoop folder:
//   version=0.5.0-beta
//   main.dll=sha256:<hex>
struct ReleaseMarker
{
    std::string version;
    std::string dll_sha256; // lowercase hex
};

std::optional<ReleaseMarker> parse_release_marker(std::string_view text);

// A build from a release zip: its release.txt names this version and the main.dll that is running.
// A build copied in by deploy.ps1 (or by hand) leaves an older release.txt behind or none, so it counts as a
// dev build.
bool is_release_install(const std::optional<ReleaseMarker>& marker, std::string_view version,
                        std::string_view dll_sha256);

} // namespace gsscoop::core
