#pragma once
// GSSTracer.ini. No UE4SS in here so it can be unit-tested.
#include "TraceFilter.h"

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace gsstracer
{

struct TracerConfig
{
    FilterSettings filter;
    bool hook_script{true};
    bool hook_native{true};
    bool hook_events{true};
    std::string native_prefix{"/Script/GSS2."};
    double baseline_seconds{5.0};
    std::vector<std::string> param_functions; // log arguments for paths containing one of these
    std::size_t max_value_chars{120};
    std::vector<std::string> dump_script; // full function paths whose bytecode is written at each trace start
};

TracerConfig load_or_create_tracer_config(const std::filesystem::path& path);

// Native hooks are only installed for functions that matched at the time, so a change to these settings
// means removing the hooks and installing them again.
bool needs_new_hooks(const TracerConfig& before, const TracerConfig& after);

} // namespace gsstracer
