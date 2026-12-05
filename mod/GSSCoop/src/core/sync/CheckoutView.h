#pragma once
// What a watching player knows of the other players' checkouts and fill-ups, from their streams
// (docs/systems/shop.md, "Implemented: watching other players' checkouts"). Says which belt copies to
// make and remove; the game layer spawns and moves them.
#include "core/protocol/WatchMessages.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace gsscoop::core
{

struct BeltChange
{
    enum class Kind
    {
        Add,    // a copy of product for this slot
        Remove, // the copy of this slot
        Clear,  // every copy of this player's
    };

    Kind kind{Kind::Add};
    PlayerId player{k_no_player};
    std::uint16_t slot{};
    std::string product;
    float scale{1.f};
    bool failed{};
};

class CheckoutView
{
  public:
    // The sender repeats Begin every CheckoutFeed::k_refresh and sends fuel every FuelFeed::k_interval.
    static constexpr double k_belt_quiet_for = 8.0;
    static constexpr double k_fuel_quiet_for = 3.0;

    struct BeltItem
    {
        std::string product;
        float scale{1.f};
    };

    struct Belt
    {
        NetId station{k_no_entity};
        CheckoutCounters counters;
        std::map<std::uint16_t, BeltItem> items;
        double heard{};
        std::uint32_t last_seq{};
    };

    struct Fill
    {
        NetId station{k_no_entity};
        float litres{};
        float target{};
        double heard{};
    };

    std::vector<BeltChange> on_event(PlayerId from, const CheckoutEventMsg& msg, double now);
    // The poses of slots this side knows, or none for a late packet or another register.
    std::vector<BeltItemPose> on_items(PlayerId from, const CheckoutItemsMsg& msg, double now);
    // False for a late packet.
    bool on_fuel(PlayerId from, const FuelProgressMsg& msg, double now);
    // Clears the players that went quiet.
    std::vector<BeltChange> expire(double now);
    std::vector<BeltChange> drop_player(PlayerId id);
    void clear();

    const Belt* belt(PlayerId id) const;
    const Fill* fill(PlayerId id) const;
    // A short line for the player's name tag; empty while it does neither.
    std::string activity(PlayerId id) const;
    const std::map<PlayerId, Belt>& belts() const { return m_belts; }
    const std::map<PlayerId, Fill>& fills() const { return m_fills; }

  private:
    std::map<PlayerId, Belt> m_belts;
    std::map<PlayerId, Fill> m_fills;
    std::map<PlayerId, std::uint32_t> m_fuel_seq;
};

std::string checkout_text(const CheckoutCounters& counters);
std::string fuel_text(float litres, float target);

} // namespace gsscoop::core
