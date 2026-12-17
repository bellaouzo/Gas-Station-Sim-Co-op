#include "ClockShare.h"

#include "core/protocol/DigestMessages.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"

#include <cstdint>
#include <format>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// FTimeStruct as dumped (GSS2.hpp): Minutes +0, Hours +4, Days +8, TimeOfDay +0xC.
struct RawTime
{
    std::int32_t minutes;
    std::int32_t hours;
    std::int32_t days;
    float time_of_day;
};
static_assert(sizeof(RawTime) == 0x10);

const Prop<RawTime> k_time{L"TimeStruct",
                           {{L"Minutes", 0x0, 4}, {L"Hours", 0x4, 4}, {L"Days", 0x8, 4}, {L"TimeOfDay", 0xC, 4}}};
// Ultra_Dynamic_Sky_BP_C
const Prop<float> k_sky_time{L"Time of Day"};
const Prop<float> k_sky_internal_time{L"Internal Time of Day"};
const LayoutTable k_layout{"time sync",
                           {{L"/Script/GSS2.GSSGameState", {&k_time}},
                            {L"/Game/UltraDynamicSky/Blueprints/Ultra_Dynamic_Sky_BP.Ultra_Dynamic_Sky_BP_C",
                             {&k_sky_time, &k_sky_internal_time}}}};

core::GameClock clock_of(const core::TimeSyncMsg& t)
{
    return core::GameClock{t.days, t.hours, t.minutes};
}

std::string text(const core::TimeSyncMsg& t)
{
    return std::format("day {} {:02}:{:02}", t.days, t.hours, t.minutes);
}

} // namespace

void ClockShare::routes(SyncRouter& router)
{
    router.on<core::TimeSyncMsg>(
        [this](SyncContext& ctx, core::PlayerId, const core::TimeSyncMsg& m) { on_sync(m, ctx.now); });
}

void ClockShare::start(SyncContext& ctx)
{
    m_role = ctx.role;
    m_running = check_layout("time", k_layout);
    m_first_sync = true;
    m_sync.reset();
    m_poll.reset();
}

void ClockShare::stop()
{
    m_running = false;
    m_sync.reset();
}

std::optional<core::TimeSyncMsg> ClockShare::read(double now)
{
    UObject* state = m_objects.find(L"GSSGameState", now);
    UObject* sky = m_objects.find(L"Ultra_Dynamic_Sky_BP_C", now);
    if (!state || !sky)
    {
        return std::nullopt;
    }
    const RawTime* time = k_time.ptr(state);
    const float* sky_time = k_sky_time.ptr(sky);
    const float* sky_internal = k_sky_internal_time.ptr(sky);
    if (!time || !sky_time || !sky_internal || time->days < 0 || time->hours < 0 || time->hours > 23 ||
        time->minutes < 0 || time->minutes > 59)
    {
        return std::nullopt;
    }
    return core::TimeSyncMsg{static_cast<std::uint32_t>(time->days),
                             static_cast<std::uint8_t>(time->hours),
                             static_cast<std::uint8_t>(time->minutes),
                             time->time_of_day,
                             *sky_time,
                             *sky_internal};
}

void ClockShare::write(const core::TimeSyncMsg& t)
{
    UObject* state = m_objects.cached(L"GSSGameState");
    UObject* sky = m_objects.cached(L"Ultra_Dynamic_Sky_BP_C");
    if (!state || !sky)
    {
        return;
    }
    k_time.set(state, RawTime{t.minutes, t.hours, static_cast<std::int32_t>(t.days), t.time_of_day});
    // The sky keeps its own clock; without this the sun stays where the local clock had it.
    k_sky_time.set(sky, t.sky_time);
    k_sky_internal_time.set(sky, t.sky_internal_time);
}

void ClockShare::tick(SyncContext& ctx)
{
    const double now = ctx.now;
    if (!m_running || m_role != core::Role::Host || !m_poll.due(now))
    {
        return;
    }
    if (const auto t = read(now); t && m_sync.minute_changed(clock_of(*t)))
    {
        ctx.out.broadcast(*t);
    }
}

void ClockShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    const double now = ctx.now;
    if (!m_running)
    {
        return;
    }
    if (const auto t = read(now))
    {
        ctx.out.to_player(id, *t);
    }
}

std::optional<std::int64_t> ClockShare::total_minutes(double now)
{
    if (const auto t = m_running ? read(now) : std::nullopt)
    {
        return core::total_minutes(clock_of(*t));
    }
    return std::nullopt;
}

void ClockShare::on_sync(const core::TimeSyncMsg& host, double now)
{
    if (!m_running)
    {
        return;
    }
    const auto local = read(now);
    if (!local)
    {
        return;
    }
    if (!core::ClockSync::needs_snap(clock_of(*local), clock_of(host)))
    {
        return;
    }
    write(host);
    if (std::exchange(m_first_sync, false))
    {
        log_info("time", std::format("using the host's clock: {} (was {})", text(host), text(*local)));
    }
    else
    {
        trace(core::LogCat::Money, "time", "clock corrected to {} (was {})", text(host), text(*local));
    }
    if (m_sync.snapped(now))
    {
        log_warn("time", "the local clock keeps drifting back after being set; something else drives it "
                         "(see docs/systems/time.md, open questions)");
    }
}

} // namespace gsscoop::game
