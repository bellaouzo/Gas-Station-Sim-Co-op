#pragma once
// The Host tools tab's look: its colors, a style scope that leaves the rest of the UE4SS window alone,
// and the few widgets ImGui has no style for. GUI thread only.
#include <imgui.h>

namespace gsscoop::game::tools_style
{

inline constexpr ImU32 k_bg = IM_COL32(0x0B, 0x0C, 0x0E, 0xFF);
inline constexpr ImU32 k_bar = IM_COL32(0x11, 0x13, 0x17, 0xFF);
inline constexpr ImU32 k_side = IM_COL32(0x0E, 0x10, 0x13, 0xFF);
inline constexpr ImU32 k_border = IM_COL32(0x22, 0x25, 0x2B, 0xFF);
inline constexpr ImU32 k_line = IM_COL32(0x1C, 0x1F, 0x25, 0xFF);
inline constexpr ImU32 k_text = IM_COL32(0xE7, 0xE9, 0xEC, 0xFF);
inline constexpr ImU32 k_soft = IM_COL32(0xC9, 0xCD, 0xD3, 0xFF);
inline constexpr ImU32 k_muted = IM_COL32(0x9A, 0xA0, 0xA9, 0xFF);
inline constexpr ImU32 k_dim = IM_COL32(0x7C, 0x82, 0x8C, 0xFF);
inline constexpr ImU32 k_accent = IM_COL32(0xF5, 0xB8, 0x3D, 0xFF);
inline constexpr ImU32 k_accent_hover = IM_COL32(0xFF, 0xD2, 0x7A, 0xFF);
inline constexpr ImU32 k_accent_bg = IM_COL32(0x2A, 0x24, 0x16, 0xFF);
inline constexpr ImU32 k_field = IM_COL32(0x18, 0x1B, 0x20, 0xFF);
inline constexpr ImU32 k_field_border = IM_COL32(0x2C, 0x30, 0x38, 0xFF);
inline constexpr ImU32 k_card = IM_COL32(0x15, 0x18, 0x1D, 0xFF);
inline constexpr ImU32 k_card_border = IM_COL32(0x26, 0x2A, 0x31, 0xFF);
inline constexpr ImU32 k_tag = IM_COL32(0x1C, 0x20, 0x26, 0xFF);
inline constexpr ImU32 k_selected = IM_COL32(0x1C, 0x1F, 0x25, 0xFF);
inline constexpr ImU32 k_top_match = IM_COL32(0x1A, 0x17, 0x12, 0xFF);
inline constexpr ImU32 k_star_off = IM_COL32(0x4A, 0x4F, 0x58, 0xFF);

// Pushes the tab's colors and spacing; pops them when it goes out of scope.
class StyleScope
{
  public:
    StyleScope();
    ~StyleScope();
    StyleScope(const StyleScope&) = delete;
    StyleScope& operator=(const StyleScope&) = delete;

  private:
    int m_colors{};
    int m_vars{};
};

// One em of the current font, so sizes follow the UE4SS font scale.
float em();

void text_colored(ImU32 color, const char* text);
// Small caps-like heading ("QUICK ACTIONS").
void heading(const char* text);
// The amber button rows and the confirm popup use.
bool accent_button(const char* label, const ImVec2& size = ImVec2(0, 0));
// A button with a field background; selected ones are amber.
bool toggle_button(const char* label, bool selected);
// A five-point star drawn into the current window.
void draw_star(ImDrawList* list, ImVec2 center, float radius, ImU32 color);
// A rounded label box with dark text on amber ("HOST ONLY").
void badge(const char* text);

} // namespace gsscoop::game::tools_style
