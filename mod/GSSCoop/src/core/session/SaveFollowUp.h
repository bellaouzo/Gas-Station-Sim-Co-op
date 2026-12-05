#pragma once
// Host: the host's world only gets what clients carry (a pallet, a product in the air) once they put it
// down, so a save made before that misses it. The host then saves again once their hands are empty.
#include <optional>

namespace gsscoop::core
{

class SaveFollowUp
{
  public:
    // hands empty this long first, so goods put down this tick are in the save
    static constexpr double k_quiet = 2.0;
    static constexpr double k_retry = 30.0;

    // unsettled: clients still had something the save couldn't hold
    void on_game_saved(bool unsettled);
    // every tick; true when the follow-up save should start
    bool due(bool unsettled, double now);
    // its own on_game_saved says whether yet another one is needed
    void started();
    void failed(double now);
    bool waiting() const { return m_waiting; }
    void reset();

  private:
    bool m_waiting{};
    std::optional<double> m_settled_since;
    double m_not_before{};
};

} // namespace gsscoop::core
