#pragma once
// Trace file names and the header lines at the top of each trace. No UE4SS in here so it can be unit-tested.
#include "TracerConfig.h"

#include <cstddef>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <string>
#include <string_view>

namespace gsstracer
{

struct TraceRun
{
    std::string tracer_version;
    std::string game_build; // "unknown" when no Steam appmanifest was found
    std::string role;       // from GSSCOOP_ROLE, cleaned; empty when it isn't set
    std::uint32_t pid{};
};

// Letters and digits only, so it is safe in a file name.
std::string clean_role(std::string_view role);

// trace-host-20261214-150203.log, or trace-pid1234-20261214-150203.log without a role.
std::string trace_file_name(std::string_view role, std::uint32_t pid, const std::tm& started);

// script-<Class>-<Function>.txt for a function path such as /Game/A/B.B_C:DoThing.
std::string script_file_name(std::string_view function_path);

std::string trace_header(const TraceRun& run, const TracerConfig& config, const std::tm& started,
                         std::size_t muted_at_start);

// The "buildid" value of a Steam appmanifest, or empty.
std::string manifest_build_id(std::string_view acf_text);

// Looks for the game's appmanifest in `from` and every folder above it.
std::string read_game_build(const std::filesystem::path& from);

} // namespace gsstracer
