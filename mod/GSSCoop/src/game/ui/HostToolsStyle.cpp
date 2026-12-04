#include "HostToolsStyle.h"

#include <cmath>

namespace gsscoop::game::tools_style
{
namespace
{

ImVec4 color(ImU32 c)
{
    return ImGui::ColorConvertU32ToFloat4(c);
}

} // namespace

StyleScope::StyleScope()
{
    const auto push = [this](ImGuiCol idx, ImU32 c) {
        ImGui::PushStyleColor(idx, c);
        ++m_colors;
    };
    push(ImGuiCol_Text, k_text);
    push(ImGuiCol_TextDisabled, k_dim);
    push(ImGuiCol_ChildBg, k_bg);
    push(ImGuiCol_PopupBg, k_bar);
    push(ImGuiCol_Border, k_border);
    push(ImGuiCol_FrameBg, k_field);
    push(ImGuiCol_FrameBgHovered, k_field);
    push(ImGuiCol_FrameBgActive, k_field);
    push(ImGuiCol_Button, k_field);
    push(ImGuiCol_ButtonHovered, k_selected);
    push(ImGuiCol_ButtonActive, k_accent_bg);
    push(ImGuiCol_Header, k_selected);
    push(ImGuiCol_HeaderHovered, k_selected);
    push(ImGuiCol_HeaderActive, k_accent_bg);
    push(ImGuiCol_ScrollbarBg, k_bg);
    push(ImGuiCol_ScrollbarGrab, k_field_border);
    push(ImGuiCol_Separator, k_border);
    push(ImGuiCol_NavCursor, k_accent);
    push(ImGuiCol_ModalWindowDimBg, IM_COL32(0, 0, 0, 0x99));

    const auto var = [this](ImGuiStyleVar idx, auto value) {
        ImGui::PushStyleVar(idx, value);
        ++m_vars;
    };
    const float u = em();
    var(ImGuiStyleVar_ChildRounding, 0.7f * u);
    var(ImGuiStyleVar_FrameRounding, 0.45f * u);
    var(ImGuiStyleVar_PopupRounding, 0.7f * u);
    var(ImGuiStyleVar_ScrollbarRounding, 0.45f * u);
    var(ImGuiStyleVar_FrameBorderSize, 1.f);
    var(ImGuiStyleVar_ChildBorderSize, 1.f);
    var(ImGuiStyleVar_FramePadding, ImVec2(0.75f * u, 0.45f * u));
    var(ImGuiStyleVar_ItemSpacing, ImVec2(0.6f * u, 0.45f * u));
    var(ImGuiStyleVar_WindowPadding, ImVec2(0.9f * u, 0.9f * u));
}

StyleScope::~StyleScope()
{
    ImGui::PopStyleVar(m_vars);
    ImGui::PopStyleColor(m_colors);
}

float em()
{
    return ImGui::GetFontSize();
}

void text_colored(ImU32 c, const char* text)
{
    ImGui::PushStyleColor(ImGuiCol_Text, c);
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
}

void heading(const char* text)
{
    text_colored(k_dim, text);
}

bool accent_button(const char* label, const ImVec2& size)
{
    ImGui::PushStyleColor(ImGuiCol_Button, k_accent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, k_accent_hover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, k_accent);
    ImGui::PushStyleColor(ImGuiCol_Text, k_bg);
    ImGui::PushStyleColor(ImGuiCol_Border, k_accent);
    const bool clicked = ImGui::Button(label, size);
    ImGui::PopStyleColor(5);
    return clicked;
}

bool toggle_button(const char* label, bool selected)
{
    ImGui::PushStyleColor(ImGuiCol_Button, selected ? k_accent_bg : k_field);
    ImGui::PushStyleColor(ImGuiCol_Border, selected ? k_accent : k_field_border);
    ImGui::PushStyleColor(ImGuiCol_Text, selected ? k_accent : k_soft);
    const bool clicked = ImGui::Button(label);
    ImGui::PopStyleColor(3);
    return clicked;
}

void draw_star(ImDrawList* list, ImVec2 center, float radius, ImU32 c)
{
    // Star-shaped around its center, so a fan of triangles from there fills it.
    constexpr int k_points = 10;
    ImVec2 p[k_points];
    for (int i = 0; i < k_points; ++i)
    {
        const float r = i % 2 == 0 ? radius : radius * 0.45f;
        const float a = -1.5707963f + static_cast<float>(i) * 3.14159265f / 5.f;
        p[i] = ImVec2(center.x + r * std::cos(a), center.y + r * std::sin(a));
    }
    for (int i = 0; i < k_points; ++i)
    {
        list->AddTriangleFilled(center, p[i], p[(i + 1) % k_points], c);
    }
}

void badge(const char* text)
{
    const float u = em();
    const ImVec2 size = ImGui::CalcTextSize(text);
    const ImVec2 pad(0.4f * u, 0.15f * u);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddRectFilled(at, ImVec2(at.x + size.x + 2 * pad.x, at.y + size.y + 2 * pad.y),
                                              k_accent, 0.3f * u);
    ImGui::GetWindowDrawList()->AddText(ImVec2(at.x + pad.x, at.y + pad.y), k_bg, text);
    ImGui::Dummy(ImVec2(size.x + 2 * pad.x, size.y + 2 * pad.y));
}

} // namespace gsscoop::game::tools_style
