#pragma once
// Text drawn on the game's HUD canvas. Game thread only, except list_key_held.
#include "core/Types.h"

#include <Unreal/FWeakObjectPtr.hpp>

#include <string>
#include <vector>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

class HookCall;
class HookRegistry;

struct NameTag
{
    float x, y, z;  // world position above the head
    std::string name;
};

struct OverlayFrame
{
    std::string status_line;  // empty draws nothing
    std::vector<std::string> toasts;  // oldest first
    std::vector<core::PlayerView> players;  // shown while the list key is held
    std::vector<NameTag> name_tags;
};

class Overlay
{
  public:
    void install(HookRegistry& hooks);
    void set_frame(OverlayFrame frame);
    // Left Alt, only while our window has focus. Safe from any thread.
    bool list_key_held() const;
    void set_enabled(bool show_overlay, bool show_name_tags);

  private:
    void draw(HookCall& call);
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
};

} // namespace gsscoop::game
