#include "CoopPanel.h"

#include "common/Ini.h"
#include "core/session/NetStats.h"
#include "core/sync/PlayerStyles.h"
#include "platform/KeyBinds.h"

#include <algorithm>
#include <cstring>
#include <imgui.h>
#include <iterator>
#include <string_view>

namespace gsscoop::game
{
namespace
{

constexpr const char* k_transports[] = {"Auto", "Steam", "Direct"};

template <std::size_t N> void copy_into(std::array<char, N>& field, const std::string& text)
{
    const std::size_t n = std::min(text.size(), N - 1);
    std::memcpy(field.data(), text.data(), n);
    field[n] = '\0';
}

int transport_index(std::string_view kind)
{
    for (int i = 0; i < static_cast<int>(std::size(k_transports)); ++i)
    {
        if (platform::same_text(kind, k_transports[i]))
        {
            return i;
        }
    }
    return platform::same_text(kind, "enet") ? 2 : 0; // the old name for Direct
}

const char* marks(const core::PlayerView& player)
{
    const bool host = player.id == core::k_host_player;
    if (host && player.is_local)
    {
        return " (host, you)";
    }
    return host ? " (host)" : player.is_local ? " (you)" : "";
}

} // namespace

void CoopPanel::render()
{
    const UiSnapshot snap = m_bridge.snapshot();
    sync_fields(snap);
    ImGui::TextWrapped("%s", snap.status_line.empty() ? "Not in a session" : snap.status_line.c_str());
    render_update(snap);
    ImGui::Separator();
    render_settings(snap);
    render_actions(snap);
    ImGui::Separator();
    render_players(snap);
    render_toasts(snap);
    ImGui::Separator();
    render_keys(snap);
    render_network(snap);
    render_footer(snap);
}

void CoopPanel::sync_fields(const UiSnapshot& snap)
{
    if (snap.player_name != m_seen_name)
    {
        m_seen_name = snap.player_name;
        if (!m_editing_name)
        {
            copy_into(m_name, snap.player_name);
        }
    }
    if (snap.join_address != m_seen_address)
    {
        m_seen_address = snap.join_address;
        if (!m_editing_address)
        {
            copy_into(m_address, snap.join_address);
        }
    }
    if (snap.room_code != m_seen_room)
    {
        m_seen_room = snap.room_code;
        if (!m_editing_room)
        {
            copy_into(m_room, snap.room_code);
        }
    }
}

void CoopPanel::render_settings(const UiSnapshot& snap)
{
    const bool enter = ImGui::InputText("Name", m_name.data(), m_name.size(), ImGuiInputTextFlags_EnterReturnsTrue);
    m_editing_name = ImGui::IsItemActive();
    ImGui::SameLine();
    if (ImGui::Button("Apply") || enter)
    {
        m_bridge.push(cmd::SetName{m_name.data()});
    }
    render_style(snap);

    const int current = transport_index(snap.transport);
    ImGui::BeginDisabled(snap.in_session);
    if (ImGui::BeginCombo("Connect by", k_transports[current]))
    {
        for (int i = 0; i < static_cast<int>(std::size(k_transports)); ++i)
        {
            if (ImGui::Selectable(k_transports[i], i == current) && i != current)
            {
                m_bridge.push(cmd::SetTransport{k_transports[i]});
            }
        }
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    if (!snap.steam_available)
    {
        ImGui::SameLine();
        ImGui::TextDisabled("Steam not available");
    }

    ImGui::InputTextWithHint("Host address", "IP address, or steam:<id64>", m_address.data(), m_address.size());
    m_editing_address = ImGui::IsItemActive();
    if (ImGui::IsItemDeactivatedAfterEdit())
    {
        m_bridge.push(cmd::SetJoinAddress{m_address.data()});
    }

    ImGui::BeginDisabled(snap.in_session);
    ImGui::InputTextWithHint("Room code", "empty = anyone can join", m_room.data(), m_room.size());
    m_editing_room = ImGui::IsItemActive();
    if (ImGui::IsItemDeactivatedAfterEdit())
    {
        m_bridge.push(cmd::SetRoomCode{m_room.data()});
    }
    ImGui::EndDisabled();
}

void CoopPanel::render_style(const UiSnapshot& snap)
{
    const std::uint8_t colour = core::colour_from_name(snap.colour).value_or(core::k_style_auto);
    if (ImGui::RadioButton("Auto##colour", colour == core::k_style_auto) && colour != core::k_style_auto)
    {
        m_bridge.push(cmd::SetColour{"Auto"});
    }
    for (std::size_t i = 0; i < core::k_palette.size(); ++i)
    {
        const auto& entry = core::k_palette[i];
        const ImVec4 rgb(static_cast<float>((entry.rgb >> 16) & 0xFF) / 255.f,
                         static_cast<float>((entry.rgb >> 8) & 0xFF) / 255.f,
                         static_cast<float>(entry.rgb & 0xFF) / 255.f, 1.f);
        ImGui::SameLine();
        if (ImGui::ColorButton(entry.name, rgb, ImGuiColorEditFlags_NoTooltip) && colour != i + 1)
        {
            m_bridge.push(cmd::SetColour{entry.name});
        }
        if (ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("%s", entry.name);
        }
        if (colour == i + 1)
        {
            const ImVec2 lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
            ImGui::GetWindowDrawList()->AddRect(ImVec2(lo.x - 2.f, lo.y - 2.f), ImVec2(hi.x + 2.f, hi.y + 2.f),
                                                IM_COL32(255, 255, 255, 255), 0.f, 0, 2.f);
        }
    }
    ImGui::SameLine();
    ImGui::Text("Colour: %s", core::colour_name(colour));

    const std::uint8_t body = core::body_from_name(snap.character).value_or(core::k_style_auto);
    if (ImGui::BeginCombo("Character", body == core::k_style_auto ? "Auto" : core::body_label(body)))
    {
        for (std::uint8_t i = 0; i <= core::k_body_count; ++i)
        {
            if (ImGui::Selectable(i == core::k_style_auto ? "Auto" : core::body_label(i), i == body) && i != body)
            {
                m_bridge.push(cmd::SetCharacter{core::body_name(i)});
            }
        }
        ImGui::EndCombo();
    }
    ImGui::TextDisabled("How the other players see you. Changes work at once, in a session too.");
}

void CoopPanel::render_actions(const UiSnapshot& snap)
{
    ImGui::BeginDisabled(snap.in_session);
    if (ImGui::Button("Host"))
    {
        if (snap.room_code != m_room.data())
        {
            m_bridge.push(cmd::SetRoomCode{m_room.data()});
        }
        m_bridge.push(cmd::Host{});
    }
    ImGui::SameLine();
    if (ImGui::Button("Join"))
    {
        if (snap.join_address != m_address.data())
        {
            m_bridge.push(cmd::SetJoinAddress{m_address.data()});
        }
        if (snap.room_code != m_room.data())
        {
            m_bridge.push(cmd::SetRoomCode{m_room.data()});
        }
        m_bridge.push(cmd::Join{});
    }
    // By code: the host uses the Room code field (or a new random code if it is empty) and the
    // client looks that code up over Steam, so no address is needed.
    if (ImGui::Button("Host with room code"))
    {
        if (snap.room_code != m_room.data())
        {
            m_bridge.push(cmd::SetRoomCode{m_room.data()});
        }
        m_bridge.push(cmd::Host{true});
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(m_room[0] == '\0');
    if (ImGui::Button("Join with room code"))
    {
        m_bridge.push(cmd::JoinCode{m_room.data()});
    }
    ImGui::EndDisabled();
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!snap.in_session);
    if (ImGui::Button("Leave"))
    {
        m_bridge.push(cmd::Leave{});
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!snap.can_invite);
    if (ImGui::Button("Invite friends"))
    {
        m_bridge.push(cmd::Invite{});
    }
    ImGui::EndDisabled();
}

void CoopPanel::render_players(const UiSnapshot& snap)
{
    if (snap.players.empty())
    {
        ImGui::TextDisabled("No players");
        return;
    }
    const bool can_kick = snap.is_host;
    const ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp;
    if (!ImGui::BeginTable("players", can_kick ? 4 : 3, flags))
    {
        return;
    }
    ImGui::TableSetupColumn("Name");
    ImGui::TableSetupColumn("Id");
    ImGui::TableSetupColumn("Ping");
    if (can_kick)
    {
        ImGui::TableSetupColumn("");
    }
    ImGui::TableHeadersRow();
    for (const auto& player : snap.players)
    {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::Text("%s%s", player.name.c_str(), marks(player));
        ImGui::TableNextColumn();
        ImGui::Text("%d", static_cast<int>(player.id));
        ImGui::TableNextColumn();
        if (player.ping_ms)
        {
            ImGui::Text("%d ms", *player.ping_ms);
        }
        else
        {
            ImGui::TextUnformatted("-");
        }
        if (can_kick && ImGui::TableNextColumn() && !player.is_local)
        {
            ImGui::PushID(player.id);
            if (ImGui::SmallButton("Kick"))
            {
                m_bridge.push(cmd::Kick{player.id});
            }
            ImGui::PopID();
        }
    }
    ImGui::EndTable();
}

void CoopPanel::render_toasts(const UiSnapshot& snap)
{
    if (snap.toasts.empty())
    {
        return;
    }
    ImGui::Spacing();
    ImGui::TextUnformatted("Recent");
    for (const auto& toast : snap.toasts)
    {
        ImGui::BulletText("%s", toast.c_str());
    }
}

void CoopPanel::render_update(const UiSnapshot& snap)
{
    if (snap.update_text.empty())
    {
        return;
    }
    if (snap.update_warning)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.75f, 0.3f, 1.0f));
    }
    ImGui::TextWrapped("%s", snap.update_text.c_str());
    if (snap.update_warning)
    {
        ImGui::PopStyleColor();
    }
    if (snap.update_progress)
    {
        ImGui::ProgressBar(*snap.update_progress);
    }
    if (!snap.update_button.empty() && ImGui::Button(snap.update_button.c_str()))
    {
        m_bridge.push(cmd::InstallUpdate{});
    }
}

void CoopPanel::render_footer(const UiSnapshot& snap)
{
    if (!snap.versions.empty())
    {
        ImGui::TextDisabled("%s", snap.versions.c_str());
    }
    if (!snap.build_warning.empty())
    {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.75f, 0.3f, 1.0f));
        ImGui::TextWrapped("%s", snap.build_warning.c_str());
        ImGui::PopStyleColor();
    }
    if (ImGui::Button("Open logs folder"))
    {
        m_bridge.push(cmd::OpenLogs{});
    }
    ImGui::SameLine();
    if (ImGui::Button("Write state to log"))
    {
        m_bridge.push(cmd::DumpState{});
    }
    constexpr auto k_write_state = static_cast<std::size_t>(platform::KeyAction::WriteState);
    const std::string key = k_write_state < snap.keys.size() ? snap.keys[k_write_state].key : std::string("None");
    ImGui::TextDisabled("Extra logging: %s (ExtraLogging in GSSCoop.ini). %s also writes the state.",
                        snap.log_setting.c_str(), key.c_str());
}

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
