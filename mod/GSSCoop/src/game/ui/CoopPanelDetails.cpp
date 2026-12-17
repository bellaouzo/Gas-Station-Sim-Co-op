// CoopPanel's Keys and Network sections, which fold away.
#include "CoopPanel.h"
#include "core/session/NetStats.h"

#include <imgui.h>

namespace gsscoop::game
{

void CoopPanel::render_keys(const UiSnapshot& snap)
{
    if (!ImGui::CollapsingHeader("Keys"))
    {
        return;
    }
    const ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp;
    if (ImGui::BeginTable("keys", 3, flags))
    {
        ImGui::TableSetupColumn("Action");
        ImGui::TableSetupColumn("Key");
        ImGui::TableSetupColumn("");
        ImGui::TableHeadersRow();
        for (int i = 0; i < static_cast<int>(snap.keys.size()); ++i)
        {
            const auto& row = snap.keys[i];
            const bool waiting = snap.capturing_key == i;
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(row.label.c_str());
            ImGui::TableNextColumn();
            if (waiting)
            {
                ImGui::TextDisabled("Press a key (Esc cancels)");
            }
            else
            {
                ImGui::TextUnformatted(row.key.c_str());
                if (!row.clash.empty())
                {
                    ImGui::SameLine();
                    ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "also used by %s", row.clash.c_str());
                }
            }
            ImGui::TableNextColumn();
            ImGui::PushID(i);
            if (waiting ? ImGui::SmallButton("Cancel") : ImGui::SmallButton("Change"))
            {
                m_bridge.push(waiting ? UiCommand{cmd::CancelCapture{}} : UiCommand{cmd::CaptureKey{i}});
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (ImGui::Button("Reset keys to defaults"))
    {
        m_bridge.push(cmd::ResetKeys{});
    }
    if (!snap.keys_note.empty())
    {
        ImGui::SameLine();
        ImGui::TextWrapped("%s", snap.keys_note.c_str());
    }
}

void CoopPanel::render_network(const UiSnapshot& snap)
{
    if (!ImGui::CollapsingHeader("Network"))
    {
        return;
    }
    if (snap.net_rows.empty())
    {
        ImGui::TextDisabled("Nothing sent or received in this session");
        return;
    }
    ImGui::Text("In %llu packets, %s. Out %llu packets, %s. Failed sends: %llu",
                static_cast<unsigned long long>(snap.net_in.packets), core::byte_text(snap.net_in.bytes).c_str(),
                static_cast<unsigned long long>(snap.net_out.packets), core::byte_text(snap.net_out.bytes).c_str(),
                static_cast<unsigned long long>(snap.send_failures));
    const ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp;
    if (!ImGui::BeginTable("network", 5, flags))
    {
        return;
    }
    ImGui::TableSetupColumn("Message");
    ImGui::TableSetupColumn("In");
    ImGui::TableSetupColumn("In bytes");
    ImGui::TableSetupColumn("Out");
    ImGui::TableSetupColumn("Out bytes");
    ImGui::TableHeadersRow();
    for (const auto& row : snap.net_rows)
    {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(core::msg_type_name(row.type).c_str());
        ImGui::TableNextColumn();
        ImGui::Text("%llu", static_cast<unsigned long long>(row.in.packets));
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(core::byte_text(row.in.bytes).c_str());
        ImGui::TableNextColumn();
        ImGui::Text("%llu", static_cast<unsigned long long>(row.out.packets));
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(core::byte_text(row.out.bytes).c_str());
    }
    ImGui::EndTable();
}

} // namespace gsscoop::game
