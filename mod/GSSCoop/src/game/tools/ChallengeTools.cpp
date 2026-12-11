#include "ChallengeTools.h"

#include "core/tools/ToolRows.h"
#include "game/quests/Challenges.h"

#include <format>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr float k_start_in = 0.5f;
constexpr float k_run_out_in = 3.f;

std::string have_text(UObject* manager)
{
    if (!manager)
    {
        return "no challenge manager here";
    }
    const auto reading = challenge::read(manager);
    if (!reading)
    {
        return "unreadable";
    }
    if (reading->kind == core::ChallengeKind::None)
    {
        return std::format("none; next in {:.0f} s", challenge::until_next(manager));
    }
    return core::challenge_text(reading->kind, reading->parts, reading->time_left);
}

} // namespace

void ChallengeTools::rows(const ToolContext& ctx, std::vector<core::ToolRow>& out)
{
    using core::ToolCategory;
    const std::string have = have_text(challenge::manager(ctx.game_state));

    auto row = tool_row("challenge:start", ToolCategory::World, "CH", "Start a timed challenge",
                        "Runs the countdown to the next timed challenge out, so the game picks one now. Turns timed "
                        "challenges on if the main game isn't finished yet",
                        "Start");
    row.have = have;
    out.push_back(row);
    row = tool_row("challenge:complete", ToolCategory::World, "CH", "Complete the challenge",
                   "Counts what the running challenge still needs (QuestChallengeManager:StatUpdated), so it ends "
                   "with its reward",
                   "Complete");
    row.have = have;
    out.push_back(row);
    row = tool_row("challenge:run-out", ToolCategory::World, "CH", "Run out the challenge timer",
                   "Sets the running timed challenge to end in 3 seconds, failed unless it is complete", "Run out");
    row.have = have;
    out.push_back(row);
}

ToolResult ChallengeTools::start_now(const ToolContext& ctx)
{
    UObject* m = challenge::manager(ctx.game_state);
    const auto reading = m ? challenge::read(m) : std::nullopt;
    if (!reading)
    {
        return failed("no challenge manager here");
    }
    if (reading->kind != core::ChallengeKind::None)
    {
        return failed(std::format("a challenge is running: {}", have_text(m)));
    }
    std::string note;
    if (challenge::post_game_on(ctx.game_state) == false)
    {
        if (!challenge::set_post_game_on(ctx.game_state, true))
        {
            return failed("couldn't turn timed challenges on (bPostGameChallengesCanActivate)");
        }
        note = "; timed challenges turned on, as after the main game";
    }
    challenge::tick_on(m);
    if (!challenge::set_until_next(m, k_start_in))
    {
        return failed("couldn't set TimeUntilChallenge");
    }
    return done(std::format("The next timed challenge starts in {:.1f} s{}", k_start_in, note));
}

ToolResult ChallengeTools::complete(const ToolContext& ctx)
{
    UObject* m = challenge::manager(ctx.game_state);
    const auto reading = m ? challenge::read(m) : std::nullopt;
    if (!reading || reading->kind == core::ChallengeKind::None)
    {
        return failed("no challenge is running");
    }
    const std::string before = have_text(m);
    int added = 0;
    for (const auto& part : reading->parts)
    {
        if (part.active < part.needed && challenge::add(m, part.stat, part.needed - part.active))
        {
            ++added;
        }
    }
    if (added == 0)
    {
        return failed(std::format("nothing to count: {}", before));
    }
    return done(std::format("Counted {} challenge parts to done; was {}, now {}", added, before, have_text(m)));
}

ToolResult ChallengeTools::run_out(const ToolContext& ctx)
{
    UObject* m = challenge::manager(ctx.game_state);
    const auto reading = m ? challenge::read(m) : std::nullopt;
    if (!reading || reading->kind != core::ChallengeKind::PostGame)
    {
        return failed("no timed challenge is running");
    }
    if (!challenge::set_time_left(m, k_run_out_in))
    {
        return failed("couldn't set the challenge timer");
    }
    return done(std::format("The timed challenge ends in {:.0f} s", k_run_out_in));
}

std::optional<ToolResult> ChallengeTools::run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount)
{
    (void)amount;
    if (id == "challenge:start")
    {
        return start_now(ctx);
    }
    if (id == "challenge:complete")
    {
        return complete(ctx);
    }
    if (id == "challenge:run-out")
    {
        return run_out(ctx);
    }
    return std::nullopt;
}

} // namespace gsscoop::game
