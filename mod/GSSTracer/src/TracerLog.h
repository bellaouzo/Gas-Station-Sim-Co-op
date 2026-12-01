#pragma once
// "[GSSTracer] message" into UE4SS.log and both consoles.
#include <string_view>

namespace gsstracer
{

void log_info(std::string_view message);
void log_error(std::string_view message);

} // namespace gsstracer
