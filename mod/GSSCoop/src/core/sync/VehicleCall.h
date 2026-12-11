#pragma once
// Host: calls the delivery vehicle for goods a client ordered, through the game's own spawn queue
// (AIManager.ComingVehicles, docs/systems/orders.md). The game sends one vehicle of a kind at a time and
// the vehicle takes everything pending when it spawns, so the call waits while one is queued or on the
// road. One per vehicle kind.
#include <optional>

namespace gsscoop::core
{

class VehicleCall
{
  public:
    static constexpr double k_retry_time = 5.0;
    // an entry gone from the queue with no vehicle seen by then is reported lost
    static constexpr double k_spawn_grace = 15.0;
    // how long goods wait for a vehicle still in the game's queue before a fallback delivers them
    static constexpr double k_queue_patience = 300.0;

    enum class Step
    {
        None,
        Queue,         // add the vehicle to the queue now, then report queued() or failed()
        AlreadyQueued, // the game queued one itself; it takes the goods too
        WaitForRoad,   // one is on the road already; queue it once that one is gone
        Spawned,       // a vehicle of this kind appeared and took what was pending
        Lost,          // our entry left the queue but no vehicle came
    };

    // What the game shows now: the kind is in ComingVehicles, or one is in GSSGameState.Vehicles.
    struct Seen
    {
        bool queued{};
        bool on_road{};
    };

    void want();
    Step update(const Seen& seen, double now);
    void queued(double now);
    void failed(double now) { m_retry_at = now + k_retry_time; }
    // Nothing is left to bring. True if our own entry still waits in the queue and should come out.
    bool cancel();
    bool wanted() const { return m_wanted; }
    // Our entry waits in the queue, no vehicle yet.
    bool waiting() const { return m_queued_at.has_value(); }
    std::optional<double> queued_at() const { return m_queued_at; }
    // Since when a vehicle of this kind has been in the queue, ours or the game's.
    std::optional<double> in_queue_since() const { return m_in_queue_since; }
    // A vehicle of this kind still waits in the queue, and not for too long yet.
    bool worth_waiting(double now) const;
    void clear() { *this = VehicleCall{}; }

  private:
    std::optional<bool> m_on_road;
    std::optional<double> m_queued_at;
    std::optional<double> m_in_queue_since;
    double m_retry_at{};
    bool m_wanted{};
    bool m_told_wait{};
};

} // namespace gsscoop::core
