#pragma once
// The player list with ping and the GSSCoop version in its footer, shown while Left Alt is held.
#include "HudFrame.h"
#include "HudStyle.h"

#include <optional>

namespace gsscoop::game
{

class HudCanvas;
class HudIcons;

class PlayerList
{
  public:
    void tick(bool held, double dt);
    // where it is on screen while any of it shows, so name tags can keep clear
    std::optional<Rect> rect(const OverlayFrame& frame, float screen_w) const;
    void draw(HudCanvas& canvas, const HudIcons& icons, const OverlayFrame& frame, float screen_w);

  private:
    void draw_header(HudCanvas& canvas, const HudIcons& icons, const Rect& box, int count);
    void draw_row(HudCanvas& canvas, const HudIcons& icons, const core::PlayerView& player, float x, float y,
                  bool last);
    void draw_footer(HudCanvas& canvas, const OverlayFrame& frame, float x, float y);

    float m_alpha{};
};

} // namespace gsscoop::game
