#include "SaveTools.h"

#include "platform/SaveGuard.h"

#include <algorithm>
#include <format>

namespace gsscoop::game
{
namespace
{

constexpr std::string_view k_prefix = "save:restore:";
constexpr double k_list_interval = 5.0;

std::string date_text(const std::string& date)
{
    return date.size() == 8 ? std::format("{}-{}-{}", date.substr(0, 4), date.substr(4, 2), date.substr(6, 2))
                            : std::string("no date");
}

} // namespace

std::string SaveTools::test_save_id() const
{
    const bool there = std::any_of(m_backups.begin(), m_backups.end(),
                                   [&](const platform::SaveBackup& b) { return b.folder == m_configured; });
    return there && !m_configured.empty() ? std::string(k_prefix) + m_configured : std::string();
}

void SaveTools::rows(const ToolContext& ctx, std::vector<core::ToolRow>& out)
{
    if (ctx.now >= m_next_list)
    {
        m_next_list = ctx.now + k_list_interval;
        m_backups = platform::list_backups(platform::default_save_dir());
    }
    for (const auto& backup : m_backups)
    {
        const bool configured = backup.folder == m_configured;
        if (!m_configured.empty() && !configured && !test_save_id().empty())
        {
            continue;
        }
        auto row = tool_row(std::string(k_prefix) + backup.folder, core::ToolCategory::Saves, "SV",
                            configured ? "Restore test save (" + backup.label + ")" : "Restore " + backup.label,
                            "Replaces the current saves, which are backed up first", "Restore");
        row.have = date_text(backup.date);
        out.push_back(std::move(row));
    }
}

std::optional<ToolResult> SaveTools::run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount)
{
    (void)ctx;
    (void)amount;
    if (!id.starts_with(k_prefix))
    {
        return std::nullopt;
    }
    const std::string folder(id.substr(k_prefix.size()));
    const bool known = std::any_of(m_backups.begin(), m_backups.end(),
                                   [&](const platform::SaveBackup& b) { return b.folder == folder; });
    if (!known)
    {
        return failed("no backup folder " + folder);
    }
    m_request = folder;
    return done("Restoring " + folder);
}

} // namespace gsscoop::game
