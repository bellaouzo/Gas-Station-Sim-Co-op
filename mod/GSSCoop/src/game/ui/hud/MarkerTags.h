#pragma once
// Players' markers: a pin in the owner's colour where they looked, with what it is on, their name and the
// distance, or a chip at the screen edge while it is out of view.
#include "HudFrame.h"
#include "HudStyle.h"

#include <vector>

namespace gsscoop::game
{

class HudCanvas;

void draw_marker_tags(HudCanvas& canvas, const std::vector<MarkerTag>& markers,
                      const std::vector<core::PlayerView>& players, Point screen);

} // namespace gsscoop::game
