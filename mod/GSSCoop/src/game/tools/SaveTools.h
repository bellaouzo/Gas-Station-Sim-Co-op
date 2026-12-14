#pragma once
// Saves rows: putting a SaveGames_backup_* folder back as the saves. The controller does the restore
// (CoopRestore.cpp); these rows only ask for it. No UObjects, so they work from the main menu too.
#include "core/Every.h"
#include "platform/SaveBackups.h"
#include "ToolSet.h"

#include <filesystem>
#include <string>
#include <utility>

namespace gsscoop::game
{

class SaveTools final : public ToolSet
{
  public:
    // configured: [Debug] HostToolsBackup, a folder name or empty
    explicit SaveTools(std::string configured) : m_configured(std::move(configured)) {}

    void rows(const ToolContext& ctx, std::vector<core::ToolRow>& out) override;
    std::optional<ToolResult> run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount) override;

    // The configured backup's row id, or empty if it isn't there.
    std::string test_save_id() const;
    // A folder to restore, once.
    std::optional<std::string> take_request() { return std::exchange(m_request, std::nullopt); }

  private:
    std::string m_configured;
    std::vector<platform::SaveBackup> m_backups;
    core::Every m_list{5.0};
    std::optional<std::string> m_request;
};

} // namespace gsscoop::game
