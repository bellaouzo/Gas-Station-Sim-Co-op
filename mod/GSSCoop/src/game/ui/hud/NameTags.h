#pragma once
// Names above other players, and markers at the screen edge for players out of view.
#include "HudFrame.h"
#include "HudStyle.h"

#include <optional>
#include <vector>

namespace gsscoop::game
{

class HudCanvas;
class HudIcons;

// Tags that would land under `avoid` (the player list) are skipped.
void draw_name_tags(HudCanvas& canvas, const HudIcons& icons, const std::vector<NameTag>& tags,
                    const std::vector<core::PlayerView>& players, Point screen, std::optional<Rect> avoid);

} // namespace gsscoop::game
