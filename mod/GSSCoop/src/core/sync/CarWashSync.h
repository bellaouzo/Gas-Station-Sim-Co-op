#pragma once
// Car wash (docs/systems/maintenance.md, "Implemented: car wash"). The host owns the pump pressure and
// decides when a customer's car is washed; a client reports the pressure its own washing used and asks
// the host to finish a car it washed clean.
#include "core/protocol/ActionMessages.h"
#include "core/protocol/CarWashMessages.h"
#include "core/Types.h"

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace gsscoop::core
{

// A client washed the car in a hand wash to its target and asks the host to finish it; the entity is the car.
inline constexpr ActionId k_action_car_wash_done = 101;

struct WashPressure
{
    float pressure{};
    float max{};
};

bool same_pressure(const WashPressure& a, const WashPressure& b);

// A car's wash mesh look: CarColor and RandomCoatVal.
struct WashLook
{
    float red{};
    float green{};
    float blue{};
    float alpha{};
    float coat{};
};

// One station as the host sees it. The look rides along; it doesn't count as a change.
struct WashBay
{
    NetId vehicle{k_no_entity};
    std::uint8_t flags{}; // k_wash_automatic, k_wash_done
    std::uint8_t progress{};
    std::optional<WashLook> look;
};

// Progress in whole percent of the car's target, 0 to 100. The game measures the dirt left (the average of
// the car's low-res dirt map), keeps what it measured at the start, and finishes the wash once dirt over
// start falls to the target (CarWashPercentTarget). 0 while the start is unknown.
std::uint8_t wash_percent(float dirt, float start, float target);
// Seconds of washing that use this much pressure; none when the loss rate is unknown.
std::optional<float> wash_seconds(float used, float loss_per_second);
// For logs: "empty" or "car 12, hand wash, 40%".
std::string wash_bay_text(const WashBay& b);
float squared_distance(const Vec3& a, const Vec3& b);

// A point on a car's dirt texture, 0 to 1 each way.
struct WashUv
{
    float u{};
    float v{};
};
inline constexpr int k_wash_grid = 32;
inline constexpr int k_wash_grid_points = k_wash_grid * k_wash_grid;
// The points that paint a replica's dirt from from_percent to to_percent clean: a grid over the whole
// texture, taken row by row, so 100 covers every point once. Nothing when to_percent is not above from_percent.
std::vector<WashUv> wash_strokes(std::uint8_t from_percent, std::uint8_t to_percent);
// The share of the texture to paint for a progress in percent of the car's target: a finished wash leaves
// target of the dirt, so it cleaned 1 - target of the texture.
std::uint8_t texture_percent(std::uint8_t of_target, float target);

// Gathers the strokes a pistol paints on a car into messages: one every k_interval, sooner when k_max_strokes
// are waiting, and on its own when the car or the strength changes.
class StrokeBatch
{
  public:
    static constexpr double k_interval = 0.1;

    // Adds one ApplyBrushWashes call (points past k_max_stroke_points are dropped, as the game ignores them).
    // Returns a message to send now when the batch had to be closed for it.
    std::optional<CarWashStrokesMsg> add(NetId vehicle, float strength, std::vector<WashPoint> points, double now);
    // The batch, once it has waited k_interval.
    std::optional<CarWashStrokesMsg> due(double now);
    void reset() { m_pending.reset(); }

  private:
    std::optional<CarWashStrokesMsg> m_pending;
    double m_started{};
};

class CarWashSync
{
  public:
    static constexpr float k_step = 0.01f;
    static constexpr std::uint8_t k_progress_step = 5;

    void reset();

    // Host: the pressure when it isn't the one last sent, which then counts as sent.
    std::optional<WashPressure> pressure_changed(const WashPressure& now);
    // Host: a bay's state when it changed; progress counts once it moved k_progress_step or reached 100.
    std::optional<WashBay> bay_changed(std::uint64_t station, const WashBay& now);
    void resend();
    // Host: true the first time a car is finished; the game's own finish and a client's ask both count.
    bool finish(NetId vehicle);
    bool finished(NetId vehicle) const { return m_finished.contains(vehicle); }

    // Client: the host's pressure arrived.
    void on_host(const WashPressure& p) { m_host = p; }
    const std::optional<WashPressure>& host_pressure() const { return m_host; }
    // Client: what its own washing used since the last poll (the game's counter, which the mod then sets
    // back to 0). Nothing below a step.
    std::optional<float> used(float since_last_spawn, double now);
    // Client: the host's pressure when the local gauge differs and this game used none for hold seconds.
    std::optional<WashPressure> due(const WashPressure& local, double now, double hold) const;

    // Client: true once per car, when the host says it is in a hand wash and its replica here reached
    // its target (percent 100).
    bool report_clean(const WashBay& host, std::uint8_t percent);
    // Client: true once per car the host washes automatically, to start the machine here.
    bool start_machine(const WashBay& host);
    // Client: true once per car the host washes by hand, to set its replica up for washing here.
    bool start_hand_wash(const WashBay& host);
    // Client: true once per car the host finished, to show its replica the way the game leaves a washed car.
    bool leave_washed(const WashBay& host);
    // Client: the progress to send while its own pistol washes a host car by hand: once it moved
    // k_progress_step past the last one sent (or reached 100) and is ahead of the host's.
    std::optional<std::uint8_t> progress_to_send(const WashBay& host, std::uint8_t local);

  private:
    std::optional<WashPressure> m_sent_pressure;
    std::map<std::uint64_t, WashBay> m_sent_bays;
    std::set<NetId> m_finished;
    std::optional<WashPressure> m_host;
    std::optional<double> m_used_at;
    std::set<NetId> m_reported;
    std::set<NetId> m_machines;
    std::set<NetId> m_hands;
    std::set<NetId> m_left;
    std::map<NetId, std::uint8_t> m_progress_sent;
};

} // namespace gsscoop::core
