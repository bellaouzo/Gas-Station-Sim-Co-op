#pragma once
// Host: logs what a products order changes on the game state, its AI manager and the pending order, as
// the order returns and a few seconds later, when the truck has come or not (docs/systems/orders.md,
// "host-side truck for a client's order"). Game thread only.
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
    void before(RC::Unreal::UObject* game_state, double now);
    void after();
    void tick(double now);
    void clear();

  private:
    using Snapshot = std::map<std::string, std::string>;

    Snapshot take() const;
    void log_changes(const std::string& when) const;

    RC::Unreal::FWeakObjectPtr m_state;
    Snapshot m_before;
    std::vector<double> m_follow_ups;
    double m_started{};
    int m_order{};
};

} // namespace gsscoop::game
