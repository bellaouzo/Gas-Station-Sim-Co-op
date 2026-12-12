#pragma once
// Tutorial objective Blueprints that do more on a client than finish (docs/systems/quests.md,
// "Implemented: tutorial objectives"). Game thread only.
#include <functional>
#include <vector>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

class HookRegistry;

class TutorialObjectives
{
  public:
    using ClientFn = std::function<bool()>;

    // client: true while this game is a client in a session
    void install(HookRegistry& hooks, ClientFn client);
    void tick();
    void reset() { m_removed.clear(); }

  private:
    void on_spawned(RC::Unreal::UObject* actor);

    ClientFn m_client;
    std::vector<RC::Unreal::UObject*> m_removed; // only compared, never dereferenced
};

} // namespace gsscoop::game
