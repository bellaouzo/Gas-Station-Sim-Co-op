#include "CoopPanel.h"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <iterator>
#include <string_view>

namespace gsscoop::game
{
namespace
{

constexpr const char* k_transports[] = {"Auto", "Steam", "ENet"};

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
        if (std::string_view(k_transports[i]).size() == kind.size() &&
            std::equal(kind.begin(), kind.end(), k_transports[i],
                       [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }))
        {
            return i;
        }
    }
    return 0;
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
    ImGui::Separator();
    render_settings(snap);
    render_actions(snap);
    ImGui::Separator();
    render_players(snap);
    render_toasts(snap);
    ImGui::Separator();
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

    const int current = transport_index(snap.transport);
    ImGui::BeginDisabled(snap.in_session);
    if (ImGui::BeginCombo("Transport", k_transports[current]))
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

    ImGui::InputTextWithHint("Join address", "IP for ENet, or steam:<id64>", m_address.data(), m_address.size());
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

void CoopPanel::render_footer(const UiSnapshot& snap)
{
    if (!snap.versions.empty())
    {
        ImGui::TextDisabled("%s", snap.versions.c_str());
    }
    if (ImGui::Button("Open logs folder"))
    {
        m_bridge.push(cmd::OpenLogs{});
    }
}

} // namespace gsscoop::game
