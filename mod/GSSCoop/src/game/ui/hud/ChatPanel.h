#pragma once
// The chat lines at the left of the screen, just above where the chat box opens. Each line fades on its own;
// while the box is open the recent ones show again.
#include "HudFrame.h"

#include <map>
#include <string>
#include <vector>

namespace gsscoop::game
{

class HudCanvas;

// Where the chat sits, in 1080p pixels like the rest of the HUD. ChatBox puts the text box at the same place.
inline constexpr float k_chat_left = 24.f;
inline constexpr float k_chat_width = 560.f;
inline constexpr float k_chat_box_bottom = 240.f; // from the bottom of the screen to the bottom of the box
inline constexpr float k_chat_box_height = 38.f;

class ChatPanel
{
  public:
    void draw(HudCanvas& canvas, const OverlayFrame& frame, float screen_h);

  private:
    // The text word-wrapped to the panel, the first row shortened by the name in front of it.
    const std::vector<std::string>& rows(HudCanvas& canvas, const core::ChatLineView& line, float name_w);

    std::map<std::string, std::vector<std::string>> m_rows; // by name and text
};

} // namespace gsscoop::game
