#pragma once
// The stream the player running a register or a pump sends to the players watching (docs/systems/shop.md,
// "Implemented: watching other players' checkouts"). It is fed readings and says what to send.
#include "core/protocol/WatchMessages.h"
#include "core/sync/EntityTable.h"
#include "core/sync/ItemMotion.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace gsscoop::core
{

struct BeltReading
{
    EntityHandle key{}; // the product actor
    std::string product;
    float scale{1.f};
    Vec3 pos;
    Rot3 rot;
    std::uint8_t flags{};
};

struct RegisterReading
{
    NetId station{k_no_entity};
    CheckoutCounters counters;
    std::vector<BeltReading> items;
};

class CheckoutFeed
{
  public:
    static constexpr double k_interval = 0.1;
    // Begin and every item again, so a player who joined mid-checkout sees it from then on.
    static constexpr double k_refresh = 5.0;

    // reading: the local minigame, or none when it isn't running. At most every k_interval.
    void read(const std::optional<RegisterReading>& reading, double now);
    std::vector<CheckoutEventMsg> take_events();
    std::optional<CheckoutItemsMsg> take_poses();

    bool active() const { return m_station != k_no_entity; }
    NetId station() const { return m_station; }
    const CheckoutCounters& counters() const { return m_counters; }
    void clear();

  private:
    struct Item
    {
        std::uint16_t slot{};
        std::string product;
        float scale{1.f};
        PoseGate gate;
        bool seen{};
    };

    void begin(const RegisterReading& reading, double now);
    void end();
    CheckoutEventMsg event(CheckoutStep step) const;
    CheckoutEventMsg added(const Item& item) const;
    std::uint16_t next_slot();

    NetId m_station{k_no_entity};
    CheckoutCounters m_counters;
    std::map<EntityHandle, Item> m_items;
    std::uint16_t m_last_slot{};
    double m_refresh_at{};
    std::uint32_t m_seq{};
    std::vector<CheckoutEventMsg> m_events;
    std::optional<CheckoutItemsMsg> m_poses;
};

// The fuel counter of the local player's fill-up, a few times a second while it runs.
class FuelFeed
{
  public:
    static constexpr double k_interval = 0.25;

    struct Fill
    {
        NetId station{k_no_entity};
        float litres{};
        float target{};
    };

    // fill: the local minigame, or none. At most every k_interval.
    std::optional<FuelProgressMsg> read(const std::optional<Fill>& fill);
    bool active() const { return m_station != k_no_entity; }
    void clear() { m_station = k_no_entity; }

  private:
    NetId m_station{k_no_entity};
    Fill m_last;
    std::uint32_t m_seq{};
};

} // namespace gsscoop::core
