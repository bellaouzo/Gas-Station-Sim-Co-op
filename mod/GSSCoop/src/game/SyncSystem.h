#pragma once
// What every synced game system has in common, so SyncSystems can run them as a list. Game thread only.
#include "core/session/MessageRouter.h"
#include "core/session/Outbox.h"
#include "core/session/Session.h"

#include <string>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

class EntityRegistry;
class HookRegistry;

// Only valid for the call it is passed to.
struct SyncContext
{
    const core::Session& session;
    EntityRegistry& entities;
    core::Role role;
    double now;
    core::Outbox& out;
    bool suppressed{}; // client: its own customers are skipped and the host's shown
};

using SyncRouter = core::MessageRouter<SyncContext>;

class SyncSystem
{
  public:
    virtual ~SyncSystem() = default;

    // once, when the mod loads
    virtual void install(HookRegistry&) {}
    // once, the messages this system takes; whether it is switched on or not
    virtual void routes(SyncRouter&) {}
    // like stop(), without touching game objects; before the hooks go
    virtual void detach() {}

    // each session, if switched on
    virtual void start(SyncContext& ctx)
    {
        m_role = ctx.role;
        m_running = true;
    }
    // at the end of every session, started or not
    virtual void stop() { m_running = false; }

    // every frame while a session runs
    virtual void update(RC::Unreal::UWorld*, RC::Unreal::UObject* /*local_pawn*/, double /*now*/) {}
    virtual void tick(SyncContext&) {}
    // host only
    virtual void on_join(SyncContext&, core::PlayerId) {}
    // on both sides
    virtual void on_left(SyncContext&, core::PlayerId) {}

    // Client: around game code run here only to catch up with the host (a quest objective's finish). What
    // it changes is the host's to send, so the system sends what came before and keeps the rest to itself.
    virtual void before_replay(SyncContext&) {}
    virtual void after_replay(SyncContext&) {}

    // Host: what clients have in their hands that this world gets only once they put it down, so a save
    // now would miss it ("1 pallet"); empty for nothing.
    virtual std::string unsaved() const { return {}; }

    // one line on what it still holds, logged when a session ends; empty for nothing to say
    virtual std::string dump() const { return {}; }
    // Everything it holds, for the state dump (Co-op tab or Shift+F6). Game thread.
    virtual void dump_state(std::vector<std::string>& out, double /*now*/) const
    {
        if (std::string line = dump(); !line.empty())
        {
            out.push_back(std::move(line));
        }
    }

    core::Role role() const { return m_role; }
    bool running() const { return m_running; }

  protected:
    core::Role m_role{core::Role::Host};
    bool m_running{};
};

} // namespace gsscoop::game
