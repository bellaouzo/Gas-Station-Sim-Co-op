#include "GameBuild.h"

#include "Version.h"

#include <format>

namespace gsscoop::core
{

std::string untested_build_note(std::uint32_t build)
{
    if (build == 0 || build == k_tested_game_build)
    {
        return {};
    }
    return std::format("game build {} isn't the one GSSCoop {} was tested on ({}); some features may be off", build,
                       k_mod_version, k_tested_game_build);
}

} // namespace gsscoop::core
