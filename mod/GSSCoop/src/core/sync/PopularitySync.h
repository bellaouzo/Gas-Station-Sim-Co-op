#pragma once
// Station popularity a client's own game changes (docs/systems/satisfaction.md, "Implemented: client-caused
// popularity"). The host owns popularity and the mirror puts the client's copy back, so a change whose cause
// exists only on the client (its player littering, hurting a customer) is sent to the host to apply there.
#include "core/protocol/ActionMessages.h"

#include <cstdint>
#include <optional>
#include <span>

namespace gsscoop::core
{

// args are one PopularityChange
inline constexpr ActionId k_action_popularity = 160;

// ERenown_Reasons
inline constexpr std::uint8_t k_renown_customer_died = 19;
inline constexpr std::uint8_t k_renown_player_littering = 20;

inline constexpr std::int32_t k_max_popularity_change = 10; // one call; the game changes it by one or two

struct PopularityChange
{
    std::int32_t count{}; // the UpdateHappyAngry Count: positive happy, negative angry, never 0
    std::uint8_t reason{};
};

// A reason only a client's own player can cause there. Customer visits, dirt and events are decided on the
// host already; sending those too would count them twice.
bool client_caused(std::uint8_t reason);

Bytes encode_popularity(const PopularityChange& change);
// Rejects a count of 0 or beyond k_max_popularity_change and a reason client_caused refuses.
std::optional<PopularityChange> decode_popularity(std::span<const std::uint8_t> data);

// One reading of the popularity bar: the level, then the points within it.
struct PopularityReading
{
    std::int32_t level{};
    std::int32_t count{};
};

// Whether the HUD should play its plus animation going from before to after: up a level or up in points.
// nullopt when nothing moved, to leave the game's own choice.
std::optional<bool> popularity_rose(const PopularityReading& before, const PopularityReading& after);

inline constexpr double k_level_up_settle = 1.5;   // seconds the level's award map is here before the cutscene
inline constexpr double k_level_up_max_wait = 6.0; // seconds after the level rose; plays without the map then

// The host's popularity level as a client reads it, so the client plays each level-up once. The first reading
// after reset is where the session starts and plays nothing. A reading one above every earlier one waits for
// its award map; bigger jumps (a host tool) and a level reached again after a drop play nothing, as on the host.
class LevelUpWatch
{
  public:
    void observe(std::int32_t level, double now);
    std::optional<std::int32_t> waiting() const { return m_waiting; }
    // The waiting level, once: its map has been here k_level_up_settle, or k_level_up_max_wait has passed.
    std::optional<std::int32_t> due(bool map_here, double now);
    void drop();
    void reset();

  private:
    std::optional<std::int32_t> m_highest;
    std::optional<std::int32_t> m_waiting;
    double m_since{};
    std::optional<double> m_map_since;
};

} // namespace gsscoop::core
