#pragma once
// The co-op HUD, drawn on the game's HUD canvas. Game thread only.
#include "ChatPanel.h"
#include "HudCanvas.h"
#include "HudFrame.h"
#include "HudIcons.h"
#include "platform/KeyNames.h"
#include "PlayerList.h"
#include "ToastStack.h"

#include <filesystem>
#include <Unreal/FWeakObjectPtr.hpp>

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
    // What the next draw shows. Call frame_set() after changing it.
    OverlayFrame& frame() { return m_frame; }
    void frame_set();
    // The PlayerList key, only while our window has focus.
    bool list_key_held() const;
    void set_list_key(const platform::KeyChord& key) { m_list_key = key; }
    void set_enabled(bool show_overlay, bool show_name_tags);

  private:
    void draw(HookCall& call);
    bool has_content() const;
    RC::Unreal::UObject* font();
    void check_draw_seen(double now);

    OverlayFrame m_frame;
    bool m_show{true};
    bool m_show_tags{true};
    platform::KeyChord m_list_key{0xA4}; // Left Alt
    bool m_installed{};
    RC::Unreal::FWeakObjectPtr m_hidden_by; // the HUD whose widgets F1 or photo mode hid
    RC::Unreal::FWeakObjectPtr m_font;
    bool m_font_searched{};
    bool m_drew{};
    bool m_broken{};
    double m_waiting_since{-1.0};
    bool m_no_draw_logged{};
    double m_last_draw{-1.0};
    bool m_had_content{};
    TextMetrics m_metrics;
    HudCalls m_calls;
    HudIcons m_icons;
    ToastStack m_toasts;
    PlayerList m_list;
    ChatPanel m_chat;
};

} // namespace gsscoop::game
