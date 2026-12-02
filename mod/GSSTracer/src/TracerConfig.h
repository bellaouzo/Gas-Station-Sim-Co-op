#pragma once
#include "Tracer.h"

#include <filesystem>

namespace gsstracer
{

TracerConfig load_or_create_tracer_config(const std::filesystem::path& path);

} // namespace gsstracer
