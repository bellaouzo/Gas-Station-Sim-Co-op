// The sending side of WashPistolShare: finding the wash stations and reading the pistol this machine's
// player holds.
#include "CarWashParts.h"
#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "WashPistolParts.h"
#include "WashPistolShare.h"

#include <format>
#include <string>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "washpistol";
constexpr auto k_cat = core::LogCat::Maintenance;

std::string name_of(UObject* obj)
{
    return obj ? narrow(obj->GetName()) : std::string{"a car wash station"};
}

} // namespace

void WashPistolShare::find_stations(double now)
{
    if (m_scan.waiting(now))
    {
        return;
    }
    m_scan.wait(now);
    if (!m_looked_up)
    {
        m_looked_up = true;
        m_station_class = find_object_as<UClass>(STR("/Script/GSS2.CarWashStation"));
        if (!m_station_class)
        {
            log_error(k_system, "can't find /Script/GSS2.CarWashStation; pistols in other players' hands won't show");
        }
    }
    m_stations.clear();
    for (const core::NetId id : m_entities->ids())
    {
        UObject* obj = m_entities->actor(id);
        if (m_station_class && obj && obj->IsA(m_station_class))
        {
            m_stations.push_back(id);
        }
    }
    m_pistols.assign(m_stations.size(), FWeakObjectPtr());
}

void WashPistolShare::read_mine(UObject* pawn, double now)
{
    for (std::size_t i = 0; i < m_stations.size(); ++i)
    {
        const core::NetId id = m_stations[i];
        UObject* pistol = m_pistols[i].Get();
        if (!pistol)
        {
            UObject* station = m_entities->actor(id);
            pistol = station ? station_pistol(station) : nullptr;
            m_pistols[i] = FWeakObjectPtr(pistol);
        }
        if (!pawn || !pistol || pistol_holder(pistol) != pawn)
        {
            if (m_mine.drop(id))
            {
                m_outgoing.push_back(Outgoing{{core::k_no_player, id, ++m_seq, now, 0, 0, {}, {}}, true});
                log_info(k_system,
                         std::format("this player put down the pistol of {}", name_of(m_entities->actor(id))));
            }
            continue;
        }
        const bool picked_up = !m_mine.holds(id);
        const core::PistolLook look{pistol_firing(pistol).value_or(false), pistol_nozzle(pistol).value_or(0)};
        core::Pose pose;
        read_pose(pistol, pose.pos, pose.rot);
        const core::PistolSend send = m_mine.read(id, look, pose.pos, pose.rot, now, 0.0);
        if (send == core::PistolSend::None)
        {
            continue;
        }
        const auto flags = static_cast<std::uint8_t>(core::k_pistol_held | (look.firing ? core::k_pistol_firing : 0));
        m_outgoing.push_back(Outgoing{{core::k_no_player, id, ++m_seq, now, flags, look.nozzle, pose.pos, pose.rot},
                                      send == core::PistolSend::Change});
        if (picked_up)
        {
            log_info(k_system, std::format("this player took the pistol of {}; its pose and spray go to the others",
                                           name_of(m_entities->actor(id))));
        }
        else if (send == core::PistolSend::Change)
        {
            trace(k_cat, k_system, "pistol of station {}: spraying {}, nozzle {}; sent", id, look.firing, look.nozzle);
        }
    }
}

} // namespace gsscoop::game
