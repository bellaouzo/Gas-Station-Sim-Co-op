#pragma once
// Loops a tool's use animation (ToolHold::body_anims, the one made for the puppet's skeleton) on a puppet's
// body while its holder uses the tool.
// Game thread only.
#include "core/sync/BodyAnimPick.h"
#include "core/sync/ToolHold.h"
#include "core/Types.h"

#include <map>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>

namespace RC::Unreal
{
class UObject;
class UWorld;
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
        const core::BodyAnim* tool{}; // the first of the tool's animations, which tells tools apart
        core::BodyAnimPick pick;
        bool picking{}; // pick is for this tool
        RC::Unreal::FWeakObjectPtr instance;
        RC::Unreal::FWeakObjectPtr montage;
        double next_try{};
        bool failed{}; // logged once, not tried again for this tool and skeleton
        bool logged{};
    };

    // Restarted at most this often if the body drops it.
    static constexpr double k_retry = 1.0;

    // False while an animation is still loading.
    bool pick(core::PlayerId id, RC::Unreal::UWorld* world, double now, Playing& p);
    void start(core::PlayerId id, RC::Unreal::UObject* instance, Playing& p);

    std::map<core::PlayerId, Playing> m_playing;
};

} // namespace gsscoop::game
