#pragma once
// Pump nozzles in other players' hands (docs/systems/fuel.md). Only the look: the game here still has
// the nozzle on its pump with no user. The holder streams the nozzle's pose; the host relays it.
// Game thread only.
#include "core/session/Session.h"
#include "core/sync/Interpolator.h"
#include "core/sync/ItemMotion.h"
#include "core/sync/NozzleTable.h"

#include <Unreal/FWeakObjectPtr.hpp>

#include <cstdint>
#include <map>
#include <set>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UClass;
} // namespace RC::Unreal

namespace gsscoop::game
{

class EntityRegistry;
class StationLocks;

class NozzleShare
{
  public:
    void start(EntityRegistry& entities, const StationLocks& locks);
    // Puts every nozzle shown for another player back on its pump.
    void stop();

    void update(RC::Unreal::UObject* pawn, double now);
    void tick(core::Session& session);
    void on_pose(core::Session& session, core::PlayerId from, const core::NozzlePoseMsg& msg, double now);
    void on_left(core::PlayerId id, double now);

  private:
    // Another player's nozzle as this machine shows it, and where it hung before.
    struct Shown
    {
        RC::Unreal::FWeakObjectPtr pistol;
        RC::Unreal::FWeakObjectPtr cable;
        core::PlayerId holder{core::k_no_player};
        core::Interpolator motion;
        core::Pose home;
        bool collision{true};
        bool cable_ticked{};
    };

    struct Settling
    {
        RC::Unreal::FWeakObjectPtr cable;
        double until{};
    };

    void find_pumps(double now);
    void read_mine(RC::Unreal::UObject* pawn, double now);
    void show(core::NetId station, core::PlayerId from, const core::NozzlePoseMsg& msg, double now);
    void set_up(Shown& shown, RC::Unreal::UObject* pump, RC::Unreal::UObject* pistol);
    void put_back(core::NetId station, double now);
    void place_shown(double now);
    void settle(double now);

    bool m_running{};
    EntityRegistry* m_entities{};
    const StationLocks* m_locks{};
    RC::Unreal::UClass* m_pump_class{};
    bool m_looked_up{};
    std::vector<core::NetId> m_pumps;
    double m_next_scan{};
    double m_next_read{};
    std::map<core::NetId, core::PoseGate> m_mine;
    std::vector<core::NozzlePoseMsg> m_outgoing;
    std::uint32_t m_seq{};
    core::NozzleTable m_table;
    std::map<core::NetId, Shown> m_shown;
    std::vector<Settling> m_settling;
    std::set<core::NetId> m_hose_checked;
};

} // namespace gsscoop::game
