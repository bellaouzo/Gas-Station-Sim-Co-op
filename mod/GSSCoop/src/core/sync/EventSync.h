#pragma once
// Host-only world events (docs/systems/events.md): which mirrored GSSEvents run and which ruin spawners
// hold a ruin. The host reports changes; a client works out what to start, end, spawn or remove.
#include "core/protocol/Protocol.h"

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

    struct Plan
    {
        std::vector<RunningEvent> start;
        std::vector<std::string> end; // classes
    };

    void on_events(const GameEventsMsg& msg);
    // local: the mirrored classes running on this machine. Nothing is planned before the host's first list.
    Plan plan(const std::set<std::string>& local);
    void clear();

  private:
    std::map<std::string, RunningEvent> m_wanted;
    std::map<std::string, int> m_starts; // per class, reset when the host's event ends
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
