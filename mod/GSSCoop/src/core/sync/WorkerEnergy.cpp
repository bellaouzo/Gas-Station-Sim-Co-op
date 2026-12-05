#include "WorkerEnergy.h"

namespace gsscoop::core
{

std::optional<WorkerEnergyMsg> WorkerEnergy::changed(NetId id, std::int32_t energy, double now)
{
    const auto it = m_workers.find(id);
    if (it != m_workers.end())
    {
        if (it->second.energy == energy || now - it->second.sent_at < k_worker_energy_interval)
        {
            return std::nullopt;
        }
        it->second = {energy, now, true};
    }
    else
    {
        m_workers[id] = {energy, now, true};
    }
    return WorkerEnergyMsg{id, energy};
}

void WorkerEnergy::forget(NetId id)
{
    m_workers.erase(id);
}

std::vector<WorkerEnergyMsg> WorkerEnergy::snapshot() const
{
    std::vector<WorkerEnergyMsg> out;
    for (const auto& [id, entry] : m_workers)
    {
        out.push_back({id, entry.energy});
    }
    return out;
}

bool WorkerEnergy::on_value(const WorkerEnergyMsg& msg)
{
    if (!msg.valid())
    {
        return false;
    }
    m_workers[msg.id] = {msg.energy, 0.0, false};
    return true;
}

std::vector<WorkerEnergyMsg> WorkerEnergy::unapplied() const
{
    std::vector<WorkerEnergyMsg> out;
    for (const auto& [id, entry] : m_workers)
    {
        if (!entry.applied)
        {
            out.push_back({id, entry.energy});
        }
    }
    return out;
}

void WorkerEnergy::applied(NetId id)
{
    if (const auto it = m_workers.find(id); it != m_workers.end())
    {
        it->second.applied = true;
    }
}

} // namespace gsscoop::core
