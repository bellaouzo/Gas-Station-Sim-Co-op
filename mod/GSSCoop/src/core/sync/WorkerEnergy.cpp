#include "WorkerEnergy.h"

namespace gsscoop::core
{

std::optional<WorkerEnergySend> WorkerEnergy::changed(NetId id, std::int32_t energy, double now)
{
    const auto it = m_workers.find(id);
    if (it != m_workers.end() && (it->second.energy == energy || now - it->second.sent_at < k_worker_energy_interval))
    {
        return std::nullopt;
    }
    m_workers[id] = {energy, now, true, ++m_seq};
    return WorkerEnergySend{{id, energy, m_seq}, m_streams.changed(id, now)};
}

std::vector<WorkerEnergyMsg> WorkerEnergy::settled(double now)
{
    std::vector<WorkerEnergyMsg> out;
    for (const NetId id : m_streams.settled(now))
    {
        if (const auto it = m_workers.find(id); it != m_workers.end())
        {
            it->second.seq = ++m_seq;
            out.push_back({id, it->second.energy, m_seq});
        }
    }
    return out;
}

void WorkerEnergy::forget(NetId id)
{
    m_workers.erase(id);
    m_streams.forget(id);
}

void WorkerEnergy::clear()
{
    m_workers.clear();
    m_streams.clear();
}

std::vector<WorkerEnergyMsg> WorkerEnergy::snapshot() const
{
    std::vector<WorkerEnergyMsg> out;
    for (const auto& [id, entry] : m_workers)
    {
        out.push_back({id, entry.energy, entry.seq});
    }
    return out;
}

bool WorkerEnergy::on_value(const WorkerEnergyMsg& msg)
{
    if (!msg.valid())
    {
        return false;
    }
    const auto it = m_workers.find(msg.id);
    if (it == m_workers.end() || msg.seq > it->second.seq)
    {
        m_workers[msg.id] = {msg.energy, 0.0, false, msg.seq};
    }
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
