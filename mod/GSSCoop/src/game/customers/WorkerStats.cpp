#include "WorkerStats.h"

#include "core/protocol/WorkerMessages.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"

#include <algorithm>
#include <format>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "workers";

std::optional<std::int32_t> read_energy(UObject* pawn)
{
    FunctionCall call(pawn, STR("GetEnergy"));
    if (!call.valid() || !call.invoke())
    {
        return std::nullopt;
    }
    return call.get<std::int32_t>("ReturnValue");
}

bool add_energy(UObject* pawn, float amount)
{
    FunctionCall call(pawn, STR("AddEnergy"));
    return call.valid() && call.set<float>("Energy", amount) && call.invoke();
}

} // namespace

void WorkerStats::routes(SyncRouter& router)
{
    router.on<core::WorkerEnergyMsg>([this](SyncContext&, core::PlayerId, const core::WorkerEnergyMsg& m) {
        if (m_running && m_role == core::Role::Client && !m_energy.on_value(m))
        {
            log_warn(k_system, std::format("the host sent an energy value for worker {} that can't be right", m.id));
        }
    });
}

void WorkerStats::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
}

void WorkerStats::stop()
{
    m_running = false;
    m_energy.clear();
    m_poll.reset();
    m_failed = false;
    m_logged = false;
}

void WorkerStats::tick(SyncContext& ctx)
{
    if (!m_running || m_failed || m_poll.waiting(ctx.now))
    {
        return;
    }
    m_poll.wait(ctx.now);
    if (m_role == core::Role::Host)
    {
        if (ctx.session.has_clients())
        {
            send_changes(ctx);
        }
        return;
    }
    apply_unapplied();
}

void WorkerStats::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (!m_running)
    {
        return;
    }
    for (const auto& msg : m_energy.snapshot())
    {
        ctx.out.to_player(id, msg);
    }
}

void WorkerStats::send_changes(SyncContext& ctx)
{
    std::vector<core::NetId> live;
    for (const auto& [id, pawn] : m_workers.workers())
    {
        live.push_back(id);
        const auto energy = read_energy(pawn);
        if (!energy)
        {
            m_failed = true;
            log_warn(k_system, "worker energy: GetEnergy can't be called on a worker here; energy is not shared");
            return;
        }
        if (const auto send = m_energy.changed(id, *energy, ctx.now))
        {
            ctx.out.broadcast(send->msg, send->channel);
            log_verbose(k_system, std::format("worker {} energy {}", id, send->msg.energy));
        }
    }
    for (const auto& msg : m_energy.settled(ctx.now))
    {
        ctx.out.broadcast(msg);
    }
    for (const auto& known : m_energy.snapshot())
    {
        if (std::find(live.begin(), live.end(), known.id) == live.end())
        {
            m_energy.forget(known.id);
        }
    }
}

void WorkerStats::apply_unapplied()
{
    for (const auto& want : m_energy.unapplied())
    {
        UObject* pawn = m_workers.worker(want.id);
        if (!pawn)
        {
            continue;
        }
        const auto have = read_energy(pawn);
        if (!have)
        {
            m_failed = true;
            log_warn(k_system, "worker energy: GetEnergy can't be called on a worker here; energy is not copied");
            return;
        }
        if (*have != want.energy && !add_energy(pawn, core::energy_delta(want.energy, *have)))
        {
            m_failed = true;
            log_warn(k_system, "worker energy: AddEnergy can't be called on a worker here; energy is not copied");
            return;
        }
        m_energy.applied(want.id);
        const auto now_has = read_energy(pawn);
        const std::string line = std::format("worker {} energy was {}, now {} (host {})", want.id, *have,
                                             now_has ? *now_has : -1, want.energy);
        m_logged ? log_verbose(k_system, line) : log_info(k_system, line);
        m_logged = true;
    }
}

} // namespace gsscoop::game
