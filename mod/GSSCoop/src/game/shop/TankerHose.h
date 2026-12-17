#pragma once
// The host's fuel tanker hose for everyone (docs/systems/fuel.md). The hose goes out and back, the pour
// sound plays and the valve is marked from the tanker driver's task, which only the host runs, so clients
// make the same calls on their replica tanker and station tank. Game thread only.
#include "core/Every.h"
#include "core/sync/EntityTable.h"
#include "core/sync/TankerHoseSync.h"
#include "game/shop/TankerMarkers.h"
#include "game/SyncSystem.h"

#include <map>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class CustomerShare;

class TankerHose final : public SyncSystem
{
  public:
    explicit TankerHose(CustomerShare& customers) : m_customers(customers) {}

    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    std::string dump() const override;

  private:
    // what the game last did to a nozzle or a tanker, seen by the hooks
    struct Use
    {
        RC::Unreal::FWeakObjectPtr pistol;
        RC::Unreal::FWeakObjectPtr target;
    };
    struct Sound
    {
        RC::Unreal::FWeakObjectPtr tanker;
        std::string path;
        core::Vec3 pos;
    };
    struct Applied
    {
        RC::Unreal::FWeakObjectPtr actor;
        bool out{};
        std::string target;
        bool pouring{};
        bool warned{};
    };

    bool recording() const;
    // host
    void poll(SyncContext& ctx);
    void find_tankers();
    core::HoseState read(RC::Unreal::UObject* tanker, core::NetId id, double now);
    // client
    void apply(double now);
    void apply_one(core::NetId id, const core::HoseState& want, Applied& a);
    void stow(Applied& a);
    void show_notice(bool show);
    // The nozzle actor on a tanker's hose, and the game's call that puts it on a target or back on the tanker.
    static RC::Unreal::UObject* pistol_of(RC::Unreal::UObject* tanker);
    static bool use_pistol(RC::Unreal::UObject* tanker, RC::Unreal::UObject* target);

    CustomerShare& m_customers;
    std::map<core::EntityHandle, Use> m_uses;     // per nozzle
    std::map<core::EntityHandle, Sound> m_sounds; // per tanker
    std::map<core::NetId, core::PourWatch> m_pours;
    std::map<core::NetId, RC::Unreal::FWeakObjectPtr> m_tankers; // host: the cars that are tankers
    core::HoseHost m_host;
    core::HoseClient m_client;
    std::map<core::NetId, Applied> m_applied; // client: what each replica shows
    TankerMarkers m_markers;                  // client
    bool m_show{};
    bool m_notice{}; // client: the "Fuel delivery" side notification is ours
    core::Every m_poll{0.25};
    core::Every m_scan{2.0}; // host: looking for tankers among the cars
    bool m_poll_now{};
};

} // namespace gsscoop::game
