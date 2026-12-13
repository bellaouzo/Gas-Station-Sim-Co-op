#include "CarWashSync.h"

#include "core/protocol/CarWashMessages.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

namespace gsscoop::core
{

bool same_pressure(const WashPressure& a, const WashPressure& b)
{
    return std::fabs(a.pressure - b.pressure) < CarWashSync::k_step && std::fabs(a.max - b.max) < CarWashSync::k_step;
}

std::uint8_t wash_percent(float dirt, float start, float target)
{
    if (!std::isfinite(dirt) || !std::isfinite(start) || !std::isfinite(target) || start <= 0.f || target <= 0.f ||
        target >= 1.f)
    {
        return 0;
    }
    const float left = dirt / start;
    if (left <= target)
    {
        return k_wash_full;
    }
    // Just short of the game's finish is 99, never 100.
    const float pct = std::clamp((1.f - left) / (1.f - target) * 100.f, 0.f, 99.f);
    return static_cast<std::uint8_t>(pct);
}

std::optional<float> wash_seconds(float used, float loss_per_second)
{
    if (!std::isfinite(used) || !std::isfinite(loss_per_second) || used <= 0.f || loss_per_second <= 0.f)
    {
        return std::nullopt;
    }
    return used / loss_per_second;
}

std::string wash_bay_text(const WashBay& b)
{
    if (b.vehicle == k_no_entity)
    {
        return "empty";
    }
    return std::format("car {}, {} wash, {}%{}", b.vehicle, b.flags & k_wash_automatic ? "automatic" : "hand",
                       b.progress, b.flags & k_wash_done ? ", done" : "");
}

float squared_distance(const Vec3& a, const Vec3& b)
{
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return dx * dx + dy * dy + dz * dz;
}

std::vector<WashUv> wash_strokes(std::uint8_t from_percent, std::uint8_t to_percent)
{
    std::vector<WashUv> out;
    const int to = std::min<int>(to_percent, k_wash_full) * k_wash_grid_points / k_wash_full;
    const int from = std::min<int>(from_percent, k_wash_full) * k_wash_grid_points / k_wash_full;
    for (int i = from; i < to; ++i)
    {
        const int row = i / k_wash_grid;
        const int col = i % k_wash_grid;
        // Rows run back and forth, so a part way wash leaves one clean band.
        const int x = row % 2 == 0 ? col : k_wash_grid - 1 - col;
        out.push_back(
            WashUv{(static_cast<float>(x) + 0.5f) / k_wash_grid, (static_cast<float>(row) + 0.5f) / k_wash_grid});
    }
    return out;
}

std::uint8_t texture_percent(std::uint8_t of_target, float target)
{
    const int pct = std::min<int>(of_target, k_wash_full);
    if (!std::isfinite(target) || target <= 0.f || target >= 1.f)
    {
        return static_cast<std::uint8_t>(pct);
    }
    return static_cast<std::uint8_t>(std::lround(static_cast<float>(pct) * (1.f - target)));
}

std::optional<std::uint8_t> CarWashSync::progress_to_send(const WashBay& host, std::uint8_t local)
{
    if (host.vehicle == k_no_entity || (host.flags & (k_wash_automatic | k_wash_done)) != 0 || local == 0 ||
        local > k_wash_full || local <= host.progress)
    {
        return std::nullopt;
    }
    const auto it = m_progress_sent.find(host.vehicle);
    const int sent = it != m_progress_sent.end() ? it->second : 0;
    const bool moved = local >= sent + k_progress_step || (local == k_wash_full && sent < k_wash_full);
    if (!moved)
    {
        return std::nullopt;
    }
    m_progress_sent[host.vehicle] = local;
    return local;
}

std::optional<CarWashStrokesMsg> StrokeBatch::add(NetId vehicle, float strength, std::vector<WashPoint> points,
                                                  double now)
{
    if (vehicle == k_no_entity || points.empty())
    {
        return std::nullopt;
    }
    if (points.size() > k_max_stroke_points)
    {
        points.resize(k_max_stroke_points);
    }
    std::optional<CarWashStrokesMsg> out;
    if (m_pending && (m_pending->vehicle != vehicle || m_pending->strength != strength ||
                      m_pending->strokes.size() >= k_max_strokes))
    {
        out = std::exchange(m_pending, std::nullopt);
    }
    if (!m_pending)
    {
        m_pending = CarWashStrokesMsg{vehicle, strength, {}};
        m_started = now;
    }
    m_pending->strokes.push_back(WashStroke{std::move(points)});
    return out;
}

std::optional<CarWashStrokesMsg> StrokeBatch::due(double now)
{
    if (!m_pending || now - m_started < k_interval)
    {
        return std::nullopt;
    }
    return std::exchange(m_pending, std::nullopt);
}

void CarWashSync::reset()
{
    resend();
    m_finished.clear();
    m_host.reset();
    m_used_at.reset();
    m_reported.clear();
    m_machines.clear();
    m_hands.clear();
    m_left.clear();
    m_progress_sent.clear();
}

void CarWashSync::resend()
{
    m_sent_pressure.reset();
    m_sent_bays.clear();
}

std::optional<WashPressure> CarWashSync::pressure_changed(const WashPressure& now)
{
    if (m_sent_pressure && same_pressure(*m_sent_pressure, now))
    {
        return std::nullopt;
    }
    m_sent_pressure = now;
    return now;
}

std::optional<WashBay> CarWashSync::bay_changed(std::uint64_t station, const WashBay& now)
{
    auto it = m_sent_bays.find(station);
    if (it != m_sent_bays.end())
    {
        const WashBay& sent = it->second;
        const int moved = std::abs(int{now.progress} - int{sent.progress});
        const bool progressed = moved >= k_progress_step || (moved > 0 && now.progress == k_wash_full);
        if (sent.vehicle == now.vehicle && sent.flags == now.flags && !progressed)
        {
            return std::nullopt;
        }
    }
    m_sent_bays[station] = now;
    return now;
}

bool CarWashSync::finish(NetId vehicle)
{
    return vehicle != k_no_entity && m_finished.insert(vehicle).second;
}

std::optional<float> CarWashSync::used(float since_last_spawn, double now)
{
    if (!std::isfinite(since_last_spawn) || since_last_spawn < k_step)
    {
        return std::nullopt;
    }
    m_used_at = now;
    return since_last_spawn;
}

std::optional<WashPressure> CarWashSync::due(const WashPressure& local, double now, double hold) const
{
    if (!m_host || same_pressure(*m_host, local))
    {
        return std::nullopt;
    }
    if (m_used_at && now - *m_used_at < hold)
    {
        return std::nullopt;
    }
    return m_host;
}

bool CarWashSync::report_clean(const WashBay& host, std::uint8_t percent)
{
    if (host.vehicle == k_no_entity || (host.flags & (k_wash_automatic | k_wash_done)) != 0 || percent < k_wash_full)
    {
        return false;
    }
    return m_reported.insert(host.vehicle).second;
}

bool CarWashSync::start_machine(const WashBay& host)
{
    if (host.vehicle == k_no_entity || (host.flags & k_wash_automatic) == 0 || (host.flags & k_wash_done) != 0)
    {
        return false;
    }
    return m_machines.insert(host.vehicle).second;
}

bool CarWashSync::start_hand_wash(const WashBay& host)
{
    if (host.vehicle == k_no_entity || (host.flags & (k_wash_automatic | k_wash_done)) != 0)
    {
        return false;
    }
    return m_hands.insert(host.vehicle).second;
}

bool CarWashSync::leave_washed(const WashBay& host)
{
    if (host.vehicle == k_no_entity || (host.flags & k_wash_done) == 0)
    {
        return false;
    }
    return m_left.insert(host.vehicle).second;
}

} // namespace gsscoop::core
