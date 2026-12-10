#pragma once
// Repair cars of the host's customers (docs/systems/garage.md). The host tracks what clients were told.
// A client keeps the host's broken parts per car, sets its replica's parts to match, and notices a part its
// own player fixed so the host can fix it too.
#include "core/protocol/ActionMessages.h"
#include "core/protocol/GarageMessages.h"
#include "core/sync/EntityTable.h"
#include "core/Types.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace gsscoop::core
{

// entity = the car; args = the part's index in VehiclesParts, then 1 if the fix succeeded, 0 if it failed
inline constexpr ActionId k_action_garage_fix = 102;
// entity = the car lift; args = the button pressed, 0 for Button, 1 for Button1
inline constexpr ActionId k_action_garage_lift = 103;

struct GarageCar
{
    NetId lift{k_no_entity};
    std::uint8_t flags{};
    Bytes parts; // k_part_* bits per part

    bool operator==(const GarageCar&) const = default;
};

GarageCarMsg garage_msg(NetId vehicle, const GarageCar& car);
std::string garage_car_text(const GarageCar& car);

class GarageHost
{
  public:
    // The message to broadcast when the car differs from what clients last got.
    std::optional<GarageCarMsg> observe(NetId vehicle, const GarageCar& car);
    // Forgets every car missing from `live` and returns them, for GarageCarGone.
    std::vector<NetId> keep_only(const std::set<NetId>& live);
    std::vector<GarageCarMsg> snapshot() const;
    const GarageCar* find(NetId vehicle) const;
    std::size_t size() const { return m_sent.size(); }
    void clear() { m_sent.clear(); }

  private:
    std::map<NetId, GarageCar> m_sent;
};

// What a client does to one replica this poll.
struct GaragePlan
{
    struct Set
    {
        std::size_t part{};
        std::uint8_t state{}; // k_part_* bits
    };
    std::vector<Set> set;            // parts to make match the host's
    std::vector<std::size_t> report; // parts this player fixed here; ask the host
    bool size_mismatch{};            // the replica has a different number of parts
};

class GarageClient
{
  public:
    void on_msg(const GarageCarMsg& msg);
    void on_gone(NetId vehicle);
    // `local` is the replica's k_part_* bits now; `replica` changes when the replica is replaced.
    GaragePlan plan(NetId vehicle, EntityHandle replica, const Bytes& local);
    // The host answered a report: denied puts the part back to the host's state on the next plan.
    void report_done(NetId vehicle, std::size_t part, bool accepted);
    const GarageCar* host(NetId vehicle) const;
    std::vector<NetId> vehicles() const;
    std::size_t size() const { return m_cars.size(); }
    void clear() { m_cars.clear(); }

  private:
    struct Car
    {
        GarageCar host;
        EntityHandle replica{};
        Bytes known; // the replica's parts as last seen or set
        std::set<std::size_t> pending;
    };

    std::map<NetId, Car> m_cars;
};

} // namespace gsscoop::core
