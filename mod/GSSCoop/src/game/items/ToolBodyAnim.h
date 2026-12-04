#pragma once
// Loops a tool's use animation (ToolHold::body_anim) on a puppet's body while its holder uses the tool.
// Game thread only.
#include "core/sync/ToolHold.h"
#include "core/Types.h"

#include <map>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

class ToolBodyAnim
{
  public:
    // character is null for the fallback cube.
    void set(core::PlayerId id, RC::Unreal::UObject* character, const core::ToolHold& hold, bool on, double now);
    void stop(core::PlayerId id);
    void forget(core::PlayerId id);
    void clear();

  private:
    struct Playing
    {
        std::string anim;
        RC::Unreal::FWeakObjectPtr instance;
        RC::Unreal::FWeakObjectPtr montage;
        double next_try{};
        bool failed{}; // logged once, not tried again for this animation
        bool logged{};
    };

    // Restarted at most this often if the body drops it.
    static constexpr double k_retry = 1.0;

    void start(core::PlayerId id, RC::Unreal::UObject* instance, const core::ToolHold& hold, Playing& p);

    std::map<core::PlayerId, Playing> m_playing;
};

} // namespace gsscoop::game
