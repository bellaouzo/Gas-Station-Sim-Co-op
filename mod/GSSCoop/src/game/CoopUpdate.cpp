// CoopController: the updater. It works on its own thread; this side shows its news and passes on the
// player's Update press.
#include "CoopController.h"
#include "core/update/VersionAdvice.h"
#include "core/Version.h"
#include "game/engine/Log.h"
#include "platform/SaveGuard.h"
#include "platform/update/UpdateFiles.h"

#include <format>
#include <utility>

namespace gsscoop::game
{

void CoopController::start_updater()
{
    // config\GSSCoop.ini sits in Mods\GSSCoop, which sits in ue4ss\Mods
    const auto mod_dir = m_config.path.parent_path().parent_path();
    auto updates = platform::updates_dir(platform::default_save_dir());
    if (updates.empty())
    {
        updates = mod_dir / "updates";
    }
    platform::Updater::Paths paths{mod_dir, updates, mod_dir.parent_path().parent_path() / "UE4SS.dll"};
    m_updater = std::make_unique<platform::Updater>(std::move(paths), core::k_mod_version);
    m_updater->start(m_config.auto_update);
    m_menu.set_version(core::version_line(m_update, true));
    m_version_line = core::version_line(m_update, false);
    if (!m_config.auto_update)
    {
        log_info("update", "AutoUpdate is off, so not looking for a newer GSSCoop");
    }
}

void CoopController::tick_updater(double now)
{
    for (const auto& line : m_updater->take_log())
    {
        game::log(line.warning ? LogLevel::Warning : LogLevel::Info, "update", line.text);
    }
    const std::uint64_t revision = m_updater->revision();
    if (revision == m_update_revision)
    {
        return;
    }
    m_update_revision = revision;
    m_update = m_updater->status();
    m_menu.set_update(core::update_button_text(m_update));
    m_menu.set_version(core::version_line(m_update, true));
    m_version_line = core::version_line(m_update, false);
    if (m_update.phase == core::UpdateStatus::Phase::Available && !std::exchange(m_update_announced, true))
    {
        m_ui.toast(std::format("GSSCoop {} is out; update it from the main menu", m_update.latest), now);
    }
}

void CoopController::install_update()
{
    if (m_updater->install())
    {
        log_info("update", "downloading the update the player asked for");
    }
}

core::UiState::MenuLine CoopController::with_update_line(core::UiState::MenuLine line) const
{
    if (!line.text.empty() || line.busy)
    {
        return line;
    }
    std::string text = core::update_menu_text(m_update);
    if (!text.empty())
    {
        line.text = std::move(text);
        line.kind = core::update_text_is_warning(m_update) ? core::ToastKind::Warning : core::ToastKind::Info;
    }
    return line;
}

void CoopController::fill_update(UiSnapshot& snap) const
{
    snap.update_text = core::update_panel_text(m_update);
    snap.update_warning = core::update_text_is_warning(m_update);
    snap.update_button = core::update_button_text(m_update);
    snap.update_progress = m_update.progress;
}

std::string CoopController::refusal_text(const core::ev::Rejected& e)
{
    const bool version = e.reason == core::RejectReason::Version || e.reason == core::RejectReason::ModVersion;
    return version && !e.message.empty() ? e.message : std::string(core::reject_reason_text(e.reason));
}

void CoopController::note_version_reject(core::RejectReason reason, double now)
{
    const bool version = reason == core::RejectReason::Version || reason == core::RejectReason::ModVersion;
    if (version && m_update.can_install())
    {
        m_ui.toast(std::format("GSSCoop {} is out; press Update on the main menu", m_update.latest), now);
    }
}

void CoopController::on_version_refused(const core::ev::VersionRefused& e, double now)
{
    std::string note = core::refused_joiner_note(e.joiner_newer);
    if (e.joiner_newer.value_or(false) && m_update.phase == core::UpdateStatus::Phase::Available)
    {
        note += std::format(" (GSSCoop {} is out)", m_update.latest);
    }
    log_warn("session", note);
    m_ui.toast(note, now, core::ToastKind::Warning);
}

} // namespace gsscoop::game
