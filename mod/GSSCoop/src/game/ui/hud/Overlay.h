#pragma once
// The co-op HUD, drawn on the game's HUD canvas. Game thread only, except list_key_held.
#include "HudCanvas.h"
#include "HudFrame.h"
#include "HudIcons.h"
#include "PlayerList.h"
#include "ToastStack.h"

#include <Unreal/FWeakObjectPtr.hpp>

#include <filesystem>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

class HookCall;
class HookRegistry;

class Overlay
{
  public:
    void install(HookRegistry& hooks, std::filesystem::path icon_dir);
    void set_frame(OverlayFrame frame);
    // Left Alt, only while our window has focus. Safe from any thread.
    bool list_key_held() const;
    void set_enabled(bool show_overlay, bool show_name_tags);

  private:
    void draw(HookCall& call);
    bool has_content() const;
    RC::Unreal::UObject* font();
    void check_draw_seen(double now);

    OverlayFrame m_frame;
    bool m_show{true};
    bool m_show_tags{true};
    bool m_installed{};
    RC::Unreal::FWeakObjectPtr m_hidden_by;  // the HUD whose widgets F1 or photo mode hid
    RC::Unreal::FWeakObjectPtr m_font;
    bool m_font_searched{};
    bool m_drew{};
    bool m_broken{};
    double m_waiting_since{-1.0};
    bool m_no_draw_logged{};
    double m_last_draw{-1.0};
    bool m_had_content{};
    TextMetrics m_metrics;
    HudIcons m_icons;
    ToastStack m_toasts;
    PlayerList m_list;
};

} // namespace gsscoop::game
