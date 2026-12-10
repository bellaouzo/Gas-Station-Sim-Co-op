#pragma once
// Host-only world events (docs/systems/events.md): which mirrored GSSEvents run and which ruin spawners
// hold a ruin. The host reports changes; a client works out what to start, end, spawn or remove.
#include "core/protocol/EventMessages.h"

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace gsscoop::core
{

class EventHost
{
  public:
    // The mirrored events running now. Returns the full list when the set of classes changed; a running
    // event's clock alone doesn't count, since it moves every game minute.
    std::optional<GameEventsMsg> update(const std::vector<RunningEvent>& running);
    GameEventsMsg snapshot() const { return {m_running}; }
    void clear() { m_running.clear(); }

  private:
    std::vector<RunningEvent> m_running;
};

class EventClient
{
  public:
    static constexpr int k_max_starts = 3;
    // How long an event the host no longer runs may stay here (its own ending fades out) before it is
    // finished by force.
    static constexpr double k_end_grace = 20.0;

    struct Plan
    {
        std::vector<RunningEvent> start;
        // classes to end now: dropped from the host's list since the last plan, or running here unwanted
        std::vector<std::string> end;
        std::vector<std::string> force; // classes still here long after the host's ended
    };

    void on_events(const GameEventsMsg& msg);
    // running: the mirrored classes running on this machine. present: the mirrored classes with anything
    // left here, an event in any state or its visuals. Nothing is planned before the host's first list.
    Plan plan(const std::set<std::string>& running, const std::set<std::string>& present, double now);
    void clear();

  private:
    std::map<std::string, RunningEvent> m_wanted;
    std::map<std::string, int> m_starts; // per class, reset when the host's event ends
    std::map<std::string, double> m_unwanted_since;
    std::set<std::string> m_started; // started here for the host and not yet dropped by it
    std::set<std::string> m_dropped;
    bool m_synced{};
};

class RuinHost
{
  public:
    // with_ruin: spawner ids holding a ruin, in any order
    std::optional<RuinStateMsg> update(std::vector<NetId> with_ruin);
    RuinStateMsg snapshot() const { return {m_with_ruin}; }
    void clear() { m_with_ruin.clear(); }

  private:
    std::vector<NetId> m_with_ruin;
};

class RuinClient
{
  public:
    static constexpr int k_max_spawns = 3;

    struct Plan
    {
        std::vector<NetId> spawn;
        std::vector<NetId> remove;
    };

    void on_state(const RuinStateMsg& msg);
    // local: every ruin spawner known here, and whether it holds a ruin
    Plan plan(const std::map<NetId, bool>& local);
    void clear();

  private:
    std::set<NetId> m_wanted;
    std::map<NetId, int> m_spawns;
    bool m_synced{};
};

} // namespace gsscoop::core
