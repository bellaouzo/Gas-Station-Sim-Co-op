#pragma once
#include "core/UiState.h"

namespace gsscoop::game
{

class HudCanvas;
class HudIcons;

// Top centre: the game's own widgets fill the corners and draw over the canvas. Returns where the
// toasts start.
float draw_status_bar(HudCanvas& canvas, const HudIcons& icons, const core::UiState::StatusView& view, float screen_w,
                      double now);

} // namespace gsscoop::game
