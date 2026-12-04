// HostToolsPanel's right column (pins and the log) and the restore confirm.
#include "HostToolsPanel.h"
#include "HostToolsStyle.h"

#include <algorithm>

namespace gsscoop::game
{
namespace
{

namespace ts = tools_style;

constexpr const char* k_confirm_title = "Restore a test save?";
constexpr const char* k_footnote = "Every change goes through the host's game, so clients get it through the normal "
                                   "sync. Money changes don't count toward the economy stats.";

} // namespace

void HostToolsPanel::render_side(const HostToolsView& view, float height)
{
    const float u = ts::em();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ts::k_side);
    ImGui::BeginChild("##side", ImVec2(0, height), ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar);

    ts::heading("PINNED");
    const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, u);
    ImGui::PushStyleColor(ImGuiCol_Border, ts::k_field_border);
    bool first = true;
    const core::ToolRow* run_row = nullptr;
    for (const auto& id : m_pins.ids())
    {
        const auto* row = find(view, id);
        if (!row)
        {
            continue;
        }
        const float width = ImGui::CalcTextSize(row->name.c_str()).x + 2 * ImGui::GetStyle().FramePadding.x;
        if (!first)
        {
            ImGui::SameLine(0, 0.4f * u);
            if (ImGui::GetCursorScreenPos().x + width > right)
            {
                ImGui::NewLine();
            }
        }
        first = false;
        ImGui::PushID(id.c_str());
        if (ImGui::Button(row->name.c_str()))
        {
            run_row = row;
        }
        ImGui::PopID();
    }
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
    if (first)
    {
        ts::text_colored(ts::k_dim, "Star a row to pin it here.");
    }
    if (run_row)
    {
        run(*run_row, m_amount);
    }

    ImGui::Spacing();
    ImGui::Spacing();
    ts::heading("LOG");
    const float foot = ImGui::CalcTextSize(k_footnote, nullptr, false, ImGui::GetContentRegionAvail().x).y + 1.2f * u;
    ImGui::BeginChild("##log", ImVec2(0, std::max(ImGui::GetContentRegionAvail().y - foot, 4.f * u)));
    const float log_right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
    if (view.log.empty())
    {
        ts::text_colored(ts::k_dim, "Nothing done yet.");
    }
    for (const auto& entry : view.log)
    {
        ImGui::PushID(static_cast<int>(entry.id));
        ts::text_colored(ts::k_dim, entry.time.c_str());
        ImGui::SameLine();
        const float undo_w = entry.can_undo || entry.undone ? 3.5f * u : 0.f;
        ImGui::PushTextWrapPos(log_right - undo_w);
        ImGui::PushStyleColor(ImGuiCol_Text, entry.undone ? ts::k_dim : ts::k_soft);
        ImGui::TextWrapped("%s", entry.text.c_str());
        ImGui::PopStyleColor();
        ImGui::PopTextWrapPos();
        if (entry.can_undo || entry.undone)
        {
            ImGui::SameLine(log_right - undo_w + 0.4f * u);
            if (entry.undone)
            {
                ts::text_colored(ts::k_dim, "undone");
            }
            else
            {
                ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(0, 0, 0, 0));
                ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(0, 0, 0, 0));
                ImGui::PushStyleColor(ImGuiCol_Text, ts::k_accent);
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, 0));
                if (ImGui::SmallButton("Undo"))
                {
                    m_bridge.push(tools_cmd::Undo{entry.id});
                }
                ImGui::PopStyleVar();
                ImGui::PopStyleColor(3);
            }
        }
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::Separator();
    ImGui::PushTextWrapPos(0);
    ts::text_colored(ts::k_dim, k_footnote);
    ImGui::PopTextWrapPos();
    ImGui::EndChild();
    ImGui::PopStyleColor();
}

void HostToolsPanel::render_confirm(const HostToolsView& view)
{
    if (std::exchange(m_open_confirm, false))
    {
        ImGui::OpenPopup(k_confirm_title);
    }
    ImGui::PushStyleColor(ImGuiCol_PopupBg, ts::k_bar);
    if (!ImGui::BeginPopupModal(k_confirm_title, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::PopStyleColor();
        return;
    }
    const float u = ts::em();
    const auto* row = find(view, m_confirm);
    const std::string folder = m_confirm.substr(std::min(m_confirm.size(), std::string_view("save:restore:").size()));
    ImGui::PushTextWrapPos(28.f * u);
    ImGui::TextWrapped("This replaces your current saves with %s.", folder.c_str());
    ts::text_colored(ts::k_muted, "Your current saves are copied to a SaveGames_backup_<today>-before-restore "
                                  "folder first. A co-op session ends, the game goes to the main menu and loads "
                                  "the restored save.");
    ImGui::PopTextWrapPos();
    ImGui::Spacing();
    if (ts::accent_button(row ? row->name.c_str() : "Restore"))
    {
        if (row)
        {
            m_bridge.push(tools_cmd::Run{row->id, core::GiveAmount::One});
        }
        m_confirm.clear();
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape, false))
    {
        m_confirm.clear();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
    ImGui::PopStyleColor();
}

} // namespace gsscoop::game
