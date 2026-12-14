#include "RepairStats.h"

#include "game/customers/CustomerShare.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "GarageParts.h"

#include <cstdint>
#include <format>
#include <string>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "garage";
// Ends every job: pays, and the customer's Task Result adds CARS_REPAIRED to the host player's StatKeeper.
// Called from the lift's Blueprint when the last part is fixed or the lift is lowered.
constexpr const char* k_finish = "/Script/GSS2.CarLift:FinishCarLiftGame";

} // namespace

void RepairStats::install(HookRegistry& hooks)
{
    hooks.on(
        k_finish, k_system, [this](HookCall& call) { before_finish(call.self()); },
        [this](HookCall&) { after_finish(); });
}

void RepairStats::start(bool host)
{
    stop();
    m_host = host;
}

void RepairStats::stop()
{
    m_scope.reset();
    m_credits.clear();
    m_finishing = core::k_no_entity;
    m_depth.reset();
    m_host = false;
}

// A finish never spans frames, so a job still open here lost its post hook.
void RepairStats::tick()
{
    if (m_scope)
    {
        log_warn(k_system,
                 "a garage job's finish never returned here; its stats stop going to the players who fixed it");
    }
    close();
}

void RepairStats::before_finish(UObject* lift)
{
    if (!m_host)
    {
        return;
    }
    const std::uint64_t frame = HookRegistry::frame();
    m_depth.enter(frame);
    if (m_depth.depth(frame) > 1)
    {
        return;
    }
    close();
    UObject* car = lift_car(lift);
    core::NetId id = core::k_no_entity;
    for (const auto& [vehicle, actor] : m_customers.host_cars())
    {
        id = actor == car ? vehicle : id;
    }
    if (!car || id == core::k_no_entity)
    {
        return;
    }
    m_finishing = id;
    const auto split = m_credits.split(id, part_states(car_parts(car)));
    if (split.clients.empty())
    {
        return;
    }
    std::string who;
    for (const core::PlayerId player : split.clients)
    {
        who += std::format("{}{}", who.empty() ? "" : ", ", player);
    }
    m_scope.emplace(split.clients, split.host_keeps);
    log_info(k_system, std::format("the job on car {} is ending; its stats go to player(s) {}{}{}", id, who,
                                   split.host_keeps ? " and the host" : ", not the host",
                                   m_scope->open() ? "" : " (stats aren't shared, so not sent)"));
}

void RepairStats::after_finish()
{
    const std::uint64_t frame = HookRegistry::frame();
    if (m_host && m_depth.leave(frame) && !m_depth.inside(frame))
    {
        close();
    }
}

void RepairStats::close()
{
    m_scope.reset();
    if (m_finishing != core::k_no_entity)
    {
        m_credits.forget(m_finishing);
        m_finishing = core::k_no_entity;
    }
}

} // namespace gsscoop::game
