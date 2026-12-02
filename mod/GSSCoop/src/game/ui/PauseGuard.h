#pragma once
// Keeps the shared world running under the pause menu while a session is up. The menu itself, its
// input mode and its close path stay the game's own. Game thread only.
#include "game/engine/HookRegistry.h"

namespace RC::Unreal
{
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

class PauseGuard
{
  public:
    void install(HookRegistry& hooks);
    void set_active(bool active) { m_active = active; }
    // undoes a pause the hook could not see (photo mode, native callers), at most one frame late
    void tick(RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn);

  private:
    void unpause(RC::Unreal::UObject* context, bool menu_open);

    RC::Unreal::UObject* m_statics{};
    bool m_active{};
    bool m_reported{};
};

} // namespace gsscoop::game
