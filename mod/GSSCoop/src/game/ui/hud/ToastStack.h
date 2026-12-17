#pragma once
// Messages under the status bar. They slide in, fade out, and the rest close the gap.
#include "core/UiState.h"

#include <map>
#include <string>
#include <vector>

namespace gsscoop::game
{

class HudCanvas;

class ToastStack
{
  public:
    void draw(HudCanvas& canvas, const std::vector<core::ToastView>& toasts, float top, float screen_w, double dt);

  private:
    const std::vector<std::string>& lines(HudCanvas& canvas, const std::string& text);

    std::map<std::string, float> m_y; // drawn top of each toast, by text
    std::map<std::string, std::vector<std::string>> m_lines;
};

} // namespace gsscoop::game
