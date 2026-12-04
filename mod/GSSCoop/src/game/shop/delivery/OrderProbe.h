#pragma once
// Host: logs what a products or fuel order changes on the game state, its AI manager and the pending
// order, as the order returns and a few seconds later, when the truck has come or not. The spawn queues
// are logged in full, every change while the probe runs, since an entry may come and go within a second
// (docs/systems/orders.md, "host-side truck for a client's order"). Game thread only.
#include <map>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class OrderProbe
{
  public:
    // what: the order call, for logs
    void before(RC::Unreal::UObject* game_state, double now, const char* what);
    void after();
    void tick(double now);
    void clear();

  private:
    using Snapshot = std::map<std::string, std::string>;

    Snapshot take() const;
    void log_changes(const std::string& when) const;
    void watch_queues(const std::string& when, bool always);

    RC::Unreal::FWeakObjectPtr m_state;
    Snapshot m_before;
    std::vector<double> m_follow_ups;
    std::string m_what;
    std::string m_coming;
    std::string m_to_spawn;
    double m_started{};
    int m_order{};
};

} // namespace gsscoop::game
