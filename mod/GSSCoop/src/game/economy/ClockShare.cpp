#include "ClockShare.h"

#include "game/engine/Log.h"

#include <cstdint>
#include <format>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <utility>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr double k_search_interval = 2.0;

// FTimeStruct as dumped (GSS2.hpp): Minutes +0, Hours +4, Days +8, TimeOfDay +0xC.
struct RawTime
{
    std::int32_t minutes;
    std::int32_t hours;
    std::int32_t days;
    float time_of_day;
};
static_assert(sizeof(RawTime) == 0x10);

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
    m_running = true;
    m_first_sync = true;
    m_sync.reset();
}

void ClockShare::stop()
{
    m_running = false;
    m_sync.reset();
}

UObject* ClockShare::find(FWeakObjectPtr& cache, const wchar_t* class_name, double now)
{
    if (UObject* obj = cache.Get(); obj && !obj->IsUnreachable())
    {
        return obj;
    }
    if (now < m_next_search)
    {
        return nullptr;
    }
    std::vector<UObject*> found;
    UObjectGlobals::FindAllOf(class_name, found);
    for (UObject* obj : found)
    {
        if (obj && !obj->IsUnreachable() && !obj->HasAnyFlags(RF_ClassDefaultObject) &&
            !obj->HasAnyFlags(RF_ArchetypeObject))
        {
            cache = FWeakObjectPtr(obj);
            return obj;
        }
    }
    return nullptr;
}

std::optional<core::TimeSyncMsg> ClockShare::read(double now)
{
    UObject* state = find(m_game_state, STR("GSSGameState"), now);
    UObject* sky = find(m_sky, STR("Ultra_Dynamic_Sky_BP_C"), now);
    if (!state || !sky)
    {
        m_next_search = now + k_search_interval;
        return std::nullopt;
    }
    const auto* time = state->GetValuePtrByPropertyNameInChain<RawTime>(STR("TimeStruct"));
    const auto* sky_time = sky->GetValuePtrByPropertyNameInChain<float>(STR("Time of Day"));
    const auto* sky_internal = sky->GetValuePtrByPropertyNameInChain<float>(STR("Internal Time of Day"));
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
    UObject* state = m_game_state.Get();
    UObject* sky = m_sky.Get();
    if (!state || !sky)
    {
        return;
    }
    if (auto* time = state->GetValuePtrByPropertyNameInChain<RawTime>(STR("TimeStruct")))
    {
        *time = RawTime{t.minutes, t.hours, static_cast<std::int32_t>(t.days), t.time_of_day};
    }
    // The sky keeps its own clock; without this the sun stays where the local clock had it.
    if (auto* sky_time = sky->GetValuePtrByPropertyNameInChain<float>(STR("Time of Day")))
    {
        *sky_time = t.sky_time;
    }
    if (auto* sky_internal = sky->GetValuePtrByPropertyNameInChain<float>(STR("Internal Time of Day")))
    {
        *sky_internal = t.sky_internal_time;
    }
}

void ClockShare::tick(SyncContext& ctx)
{
    const double now = ctx.now;
    if (!m_running || m_role != core::Role::Host)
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
        log_verbose("time", std::format("clock corrected to {} (was {})", text(host), text(*local)));
    }
    if (m_sync.snapped(now))
    {
        log_warn("time", "the local clock keeps drifting back after being set; something else drives it "
                         "(see docs/systems/time.md, open questions)");
    }
}

} // namespace gsscoop::game
