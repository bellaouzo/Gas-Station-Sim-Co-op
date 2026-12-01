#pragma once
// GSSTracer.ini: generated with commented defaults on first run.
#include "Tracer.h"

#include <filesystem>

namespace gsstracer
{

TracerConfig load_or_create_tracer_config(const std::filesystem::path& path);

} // namespace gsstracer
