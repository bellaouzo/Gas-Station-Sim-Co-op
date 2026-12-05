#pragma once
// A worker's energy by net id (docs/systems/workers.md). The host sends it when it changes, at most once
// a second per worker; a client keeps the host's value until it has been applied to the worker.
#include "core/protocol/WorkerMessages.h"

#include <map>
#include <optional>
#include <vector>

namespace gsscoop::core
{

inline constexpr double k_worker_energy_interval = 1.0;

class WorkerEnergy
{
  public:
    // Host: the message to broadcast if this reading differs from the last one sent and the worker's
    // last message is at least an interval old.
    std::optional<WorkerEnergyMsg> changed(NetId id, std::int32_t energy, double now);
    // Host: forgets a worker that is gone.
    void forget(NetId id);
    // Host: the last value sent per worker, for a joining player.
    std::vector<WorkerEnergyMsg> snapshot() const;

    // Client: the host's newest value for a worker, still to be applied. False if it is invalid.
    bool on_value(const WorkerEnergyMsg& msg);
    // Client: the values not applied yet.
    std::vector<WorkerEnergyMsg> unapplied() const;
    // Client: the worker now has this value.
    void applied(NetId id);

    void clear() { m_workers.clear(); }
    std::size_t size() const { return m_workers.size(); }

  private:
    struct Entry
    {
        std::int32_t energy{};
        double sent_at{};
        bool applied{};
    };

    std::map<NetId, Entry> m_workers;
};

// How much to add to a worker holding `have` to reach `want`; 0 when they already agree.
inline float energy_delta(std::int32_t want, std::int32_t have)
{
    return static_cast<float>(want - have);
}

} // namespace gsscoop::core
