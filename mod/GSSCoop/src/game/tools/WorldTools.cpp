#include "WorldTools.h"

#include "game/engine/ActorRead.h"
#include "game/engine/Prop.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/players/PuppetManager.h"

#include <algorithm>
#include <cstdint>
#include <format>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// FTimeStruct (GSS2.hpp): Minutes +0, Hours +4, Days +8, TimeOfDay +0xC.
struct RawTime
{
    std::int32_t minutes;
    std::int32_t hours;
    std::int32_t days;
    float time_of_day;
};
static_assert(sizeof(RawTime) == 0x10);

constexpr std::int64_t k_max_hours = 24;

struct SetTime
{
    const char* id;
    const char* name;
    std::int32_t hour;
};

constexpr SetTime k_set_times[] = {{"time:noon", "Set time to noon", 12},
                                   {"time:evening", "Set time to evening", 18},
                                   {"time:night", "Set time to night", 22}};

const Prop<RawTime> k_time{L"TimeStruct",
                           {{L"Minutes", 0x0, 4}, {L"Hours", 0x4, 4}, {L"Days", 0x8, 4}, {L"TimeOfDay", 0xC, 4}}};
// Ultra_Dynamic_Sky_BP_C
const Prop<float> k_sky_time{L"Time of Day"};
const Prop<float> k_sky_internal_time{L"Internal Time of Day"};

} // namespace

std::optional<core::GameTime> read_clock(UObject* game_state, UObject* sky)
{
    const RawTime* time = k_time.ptr(game_state);
    if (!time || time->days < 0 || time->hours < 0 || time->hours > 23 || time->minutes < 0 || time->minutes > 59)
    {
        return std::nullopt;
    }
    core::GameTime out{time->days, time->hours, time->minutes, time->time_of_day, 0.f, 0.f};
    out.sky = k_sky_time.get(sky).value_or(out.sky);
    out.sky_internal = k_sky_internal_time.get(sky).value_or(out.sky_internal);
    return out;
}

std::string WorldTools::morning_text(const ToolContext& ctx)
{
    const auto now = read_clock(ctx.game_state, nullptr);
    return now ? core::clock_text(core::shifted(*now, core::minutes_until(*now, core::k_morning_hour))) : std::string();
}

void WorldTools::rows(const ToolContext& ctx, std::vector<core::ToolRow>& out)
{
    using core::ToolCategory;
    const auto now = read_clock(ctx.game_state, nullptr);
    const std::string clock = now ? core::clock_text(*now) : std::string();
    auto row = tool_row("time:morning", ToolCategory::World, "TI", "Skip to morning", "Next 06:00", "Skip");
    row.have = clock;
    out.push_back(row);
    row = tool_row("time:hours", ToolCategory::World, "TI", "Add hours", "Game clock, 1 hour per step, max 24", "Add",
                   true);
    row.have = clock;
    out.push_back(row);
    for (const auto& set : k_set_times)
    {
        row = tool_row(set.id, ToolCategory::World, "TI", set.name,
                       std::format("Moves on to the next {:02}:00", set.hour), "Set");
        row.have = clock;
        out.push_back(row);
    }
    if (!ctx.puppets)
    {
        return;
    }
    for (const auto& player : ctx.players)
    {
        const bool there = ctx.puppets->actor(player.id) != nullptr;
        row = tool_row(std::format("player:go:{}", player.id), ToolCategory::Players, "PL", "Go to " + player.name,
                       "Teleport yourself next to them", "Go");
        row.have = there ? (player.ping_ms ? std::format("{} ms", *player.ping_ms) : std::string("here"))
                         : std::string("not spawned");
        out.push_back(row);
    }
}

ToolResult WorldTools::move_clock(const ToolContext& ctx, std::int64_t minutes)
{
    UObject* sky = m_singletons.find(L"Ultra_Dynamic_Sky_BP_C", ctx.now);
    const auto now = read_clock(ctx.game_state, sky);
    RawTime* time = now ? k_time.ptr(ctx.game_state) : nullptr;
    if (!time)
    {
        return failed("GSSGameState.TimeStruct isn't readable");
    }
    const auto next = core::shifted(*now, minutes);
    *time = RawTime{next.minutes, next.hours, next.days, next.time_of_day};
    // The sky keeps its own clock; without this the sun stays where it was.
    k_sky_time.set(sky, next.sky);
    k_sky_internal_time.set(sky, next.sky_internal);
    return done(std::format("Moved the clock from {} to {}", core::clock_text(*now), core::clock_text(next)));
}

ToolResult WorldTools::go_to(const ToolContext& ctx, core::PlayerId id)
{
    UObject* target = ctx.puppets ? ctx.puppets->actor(id) : nullptr;
    if (!target || !ctx.pawn)
    {
        return failed("that player isn't spawned here");
    }
    core::Pose pose;
    read_pose(ctx.pawn, pose.pos, pose.rot);
    const core::Vec3 there = actor_location(target);
    pose.pos = {there.x + 120.f, there.y, there.z + 20.f};
    place_actor(ctx.pawn, pose);
    return done(std::format("Went to player {}", id));
}

std::optional<ToolResult> WorldTools::run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount)
{
    const auto now = read_clock(ctx.game_state, nullptr);
    if (id == "time:morning")
    {
        return now ? move_clock(ctx, core::minutes_until(*now, core::k_morning_hour)) : failed("no clock");
    }
    if (id == "time:hours")
    {
        return move_clock(ctx, std::min(core::amount_count(amount, k_max_hours), k_max_hours) * 60);
    }
    for (const auto& set : k_set_times)
    {
        if (id == set.id)
        {
            return now ? move_clock(ctx, core::minutes_until(*now, set.hour)) : failed("no clock");
        }
    }
    if (id.starts_with("player:go:"))
    {
        const auto text = id.substr(std::string_view("player:go:").size());
        std::uint32_t player = 0;
        for (const char c : text)
        {
            player = player * 10 + static_cast<std::uint32_t>(c - '0');
        }
        return go_to(ctx, static_cast<core::PlayerId>(player));
    }
    return std::nullopt;
}

} // namespace gsscoop::game
