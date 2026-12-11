#include "MailTools.h"

#include "game/quests/Quests.h"

#include <algorithm>
#include <format>

namespace gsscoop::game
{
namespace
{

// The uncle's mails in build 22000268; the row adds the first one the history lacks.
constexpr int k_uncle_mails = 13;

std::string uncle_mail(int n)
{
    return std::format("/Game/Blueprints/Events/Mails/Mail_Uncle_{:02}.Mail_Uncle_{:02}_C", n, n);
}

bool has(const std::vector<core::MailEntry>& local, const std::string& mail)
{
    return std::any_of(local.begin(), local.end(), [&](const core::MailEntry& e) { return e.mail == mail; });
}

} // namespace

void MailTools::rows(const ToolContext& ctx, std::vector<core::ToolRow>& out)
{
    const auto local = m_mail.read(ctx.now);
    const auto unread = std::count_if(local.begin(), local.end(), [](const core::MailEntry& e) { return !e.opened; });
    auto row = tool_row("mail:add", core::ToolCategory::World, "ML", "Add a mail",
                        "Adds the first uncle mail this game lacks to the PC mail, unread, with the new mail "
                        "notification. No quest objective runs",
                        "Add");
    row.have = std::format("{} mails, {} unread", local.size(), unread);
    out.push_back(row);
}

ToolResult MailTools::add(const ToolContext& ctx)
{
    const auto local = m_mail.read(ctx.now);
    const auto clock = m_mail.clock(ctx.now);
    if (!clock)
    {
        return failed("GSSGameState.TimeStruct isn't readable");
    }
    for (int n = 1; n <= k_uncle_mails; ++n)
    {
        const std::string path = uncle_mail(n);
        if (has(local, path))
        {
            continue;
        }
        const auto added = m_mail.add({core::MailListEntry{path, *clock, false}}, ctx.now);
        if (!added)
        {
            return failed("no mail history here");
        }
        if (!added->empty())
        {
            m_mail.notify(1, ctx.now);
            return done(std::format("Added {} to the mail, unread", short_name(path)));
        }
    }
    return failed(std::format("this game already has all {} uncle mails", k_uncle_mails));
}

std::optional<ToolResult> MailTools::run(const ToolContext& ctx, std::string_view id, core::GiveAmount)
{
    if (id == "mail:add")
    {
        return add(ctx);
    }
    return std::nullopt;
}

} // namespace gsscoop::game
