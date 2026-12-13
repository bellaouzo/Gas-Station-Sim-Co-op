#pragma once
// A worker's energy by net id (docs/systems/workers.md). The host sends it when it changes, at most once
// a second per worker; a client keeps the host's value until it has been applied to the worker. A worker
// at work loses energy every game minute, so those values go out unreliable and the one it rests on is
// sent once more (StreamSettle.h).
#include "core/protocol/WorkerMessages.h"
#include "StreamSettle.h"

#include <map>
#include <optional>
#include <vector>

namespace gsscoop::core
{

inline constexpr double k_worker_energy_interval = 1.0;
// A value followed by no other for this long is the resting one.
inline constexpr double k_worker_energy_quiet = 3.0;

struct WorkerEnergySend
{
    WorkerEnergyMsg msg;
    Channel channel{Channel::Reliable};
};

class WorkerEnergy
{
  public:
    // Host: the message to broadcast if this reading differs from the last one sent and the worker's
    // last message is at least an interval old.
    std::optional<WorkerEnergySend> changed(NetId id, std::int32_t energy, double now);
    // Host: the values that went out unreliable and then stopped changing, to send again reliable.
    std::vector<WorkerEnergyMsg> settled(double now);
    // Host: forgets a worker that is gone.
    void forget(NetId id);
    // Host: the last value sent per worker, for a joining player.
    std::vector<WorkerEnergyMsg> snapshot() const;

    // Client: the host's newest value for a worker, still to be applied. False if it is invalid. A value
    // older than the one already here is dropped.
    bool on_value(const WorkerEnergyMsg& msg);
    // Client: the values not applied yet.
    std::vector<WorkerEnergyMsg> unapplied() const;
    // Client: the worker now has this value.
    void applied(NetId id);

    void clear();
    std::size_t size() const { return m_workers.size(); }

  private:
    struct Entry
    {
        std::int32_t energy{};
        double sent_at{};
        bool applied{};
        std::uint32_t seq{};
    };

    std::map<NetId, Entry> m_workers;
    StreamSet<NetId> m_streams{k_worker_energy_quiet};
    std::uint32_t m_seq{}; // host; never reset, the clients keep the last number they saw
};

// How much to add to a worker holding `have` to reach `want`; 0 when they already agree.
inline float energy_delta(std::int32_t want, std::int32_t have)
{
    return static_cast<float>(want - have);
}

} // namespace gsscoop::core
