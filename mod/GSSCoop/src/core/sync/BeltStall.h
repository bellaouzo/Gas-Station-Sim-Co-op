#pragma once
// Whether a register's belt has stopped putting out products during a checkout. The register spawns
// the next product once its belt has run for a random gap, and skips the spawn while every spawn point
// is blocked, so a belt that ran well past the longest gap with products left is stuck.

namespace gsscoop::core
{

struct BeltSample
{
    int left{};          // products still to come onto the belt
    float since_spawn{}; // ACashShop.TimeSinceLastSpawn: grows only while the belt runs, reset by a spawn
    float max_gap{};     // ACashShop.MaxBeltTimeToSpawnNextItem
};

class BeltStall
{
  public:
    enum class Change
    {
        None,
        Stalled,
        StillStalled, // every k_grace seconds of running belt after Stalled
        Resumed,
    };

    static constexpr float k_grace = 3.f;

    Change update(const BeltSample& sample);
    void reset();
    bool stalled() const { return m_stalled; }

  private:
    bool m_stalled{};
    float m_next{}; // since_spawn of the next StillStalled
};

} // namespace gsscoop::core
