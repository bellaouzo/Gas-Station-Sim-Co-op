#include "Overlay.h"

#include "common/Platform.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "MarkerTags.h"
#include "NameTags.h"
#include "platform/KeyBinds.h"
#include "StatusBar.h"

#include <algorithm>
#include <cstdint>
#include <format>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using RC::Unreal::UObject;

// The game's HUD Blueprint implements the event. The /Script/Engine.HUD declaration has no body, so the
// registry can't hook it.
constexpr const char* k_draw_hook = "/Game/NewUI/GSS_NewHUD_BP.GSS_NewHUD_BP_C:ReceiveDrawHUD";
// F1 and photo mode both hide the game's HUD widgets through this; the overlay follows it.
constexpr const char* k_hud_toggle_hook = "/Script/GSS2.GSS_NewHud:ToggleHudWidgets";
constexpr std::uint8_t k_collapsed = 1; // ESlateVisibility
constexpr std::uint8_t k_hidden = 2;
constexpr const RC::CharType* k_font_path = STR("/Engine/EngineFonts/Roboto.Roboto");
constexpr double k_no_draw_warning = 15.0;

} // namespace

void Overlay::install(HookRegistry& hooks, std::filesystem::path icon_dir)
{
    m_icons.set_dir(std::move(icon_dir));
    m_installed = hooks.post(k_draw_hook, "ui", [this](HookCall& call) { draw(call); }).has_value();
    if (!m_installed)
    {
        log_error("ui", "can't declare the HUD draw hook; the co-op overlay is off");
    }
    hooks.post(k_hud_toggle_hook, "ui", [this](HookCall& call) {
        const auto visibility = call.get<std::uint8_t>("Visibility");
        const bool hide = visibility && (*visibility == k_collapsed || *visibility == k_hidden);
        m_hidden_by = hide ? RC::Unreal::FWeakObjectPtr(call.self()) : RC::Unreal::FWeakObjectPtr();
    });
}

void Overlay::set_frame(OverlayFrame frame)
{
    m_frame = std::move(frame);
    check_draw_seen(platform::now_seconds());
}

bool Overlay::list_key_held() const
{
    return platform::chord_held(m_list_key, [](int key) { return platform::key_held(key); }) &&
           platform::own_window_has_focus();
}

void Overlay::set_enabled(bool show_overlay, bool show_name_tags)
{
    m_show = show_overlay;
    m_show_tags = show_name_tags;
}

void Overlay::check_draw_seen(double now)
{
    const bool wants_draw = m_show && (m_frame.status.mode != core::UiState::Mode::Off || !m_frame.name_tags.empty() ||
                                       !m_frame.markers.empty());
    if (m_drew || m_no_draw_logged || !m_installed || !wants_draw)
    {
        m_waiting_since = -1.0;
        return;
    }
    if (m_waiting_since < 0.0)
    {
        m_waiting_since = now;
    }
    else if (now - m_waiting_since > k_no_draw_warning)
    {
        m_no_draw_logged = true;
        log_warn("ui", std::format("'{}' hasn't run in {:.0f} s, so no co-op text is on screen. Either the hook "
                                   "never resolved or the HUD is hidden",
                                   k_draw_hook, k_no_draw_warning));
    }
}

bool Overlay::has_content() const
{
    const auto& status = m_frame.status;
    return (status.mode != core::UiState::Mode::Off && !status.primary.empty()) || !m_frame.toasts.empty() ||
           (m_show_tags && !m_frame.name_tags.empty()) || !m_frame.markers.empty() || !m_frame.chat.empty() ||
           m_list.rect(m_frame, 0.f).has_value();
}

UObject* Overlay::font()
{
    if (UObject* font = m_font.Get())
    {
        return font;
    }
    if (!std::exchange(m_font_searched, true))
    {
        UObject* font = find_object_as<UObject>(k_font_path);
        if (font)
        {
            m_font = RC::Unreal::FWeakObjectPtr(font);
            return font;
        }
        log_warn("ui", "Roboto font not found; HUD text uses the engine's default font");
    }
    return nullptr; // DrawText and GetTextSize fall back to the engine's medium font
}

void Overlay::draw(HookCall& call)
{
    if (!m_show || m_broken || (call.self() && m_hidden_by.Get() == call.self()))
    {
        return;
    }
    const auto size_x = call.get<std::int32_t>("SizeX");
    const auto size_y = call.get<std::int32_t>("SizeY");
    if (!call.self() || !size_x || !size_y || *size_x <= 0 || *size_y <= 0)
    {
        return;
    }
    UObject* hud_font = font();
    if (!std::exchange(m_drew, true))
    {
        log_info("ui",
                 std::format("first HUD draw: {}x{}, {} font", *size_x, *size_y, hud_font ? "Roboto" : "default"));
    }
    const double now = platform::now_seconds();
    const double dt = m_last_draw < 0 ? 0.0 : std::clamp(now - m_last_draw, 0.0, 0.25);
    m_last_draw = now;
    m_list.tick(!m_frame.players.empty() && list_key_held(), dt);
    // One more frame after the last thing goes, so the toast stack forgets its positions.
    const bool content = has_content();
    if (!std::exchange(m_had_content, content) && !content)
    {
        return;
    }

    const auto w = static_cast<float>(*size_x);
    const auto h = static_cast<float>(*size_y);
    const float ui = std::max(0.75f, h / 1080.f);
    m_metrics.begin_frame(ui, *size_x, *size_y, now);
    HudCanvas canvas(call.self(), hud_font, ui, m_metrics);
    if (!canvas.valid())
    {
        m_broken = true;
        log_error("ui", "the HUD has no DrawText, GetTextSize, DrawRect or Project; the co-op overlay is off");
        return;
    }
    m_icons.load(call.self());
    const Point screen{w / ui, h / ui};
    draw_marker_tags(canvas, m_frame.markers, m_frame.players, screen);
    if (m_show_tags)
    {
        draw_name_tags(canvas, m_icons, m_frame.name_tags, m_frame.players, screen, m_list.rect(m_frame, screen.x));
    }
    const float toasts_top = draw_status_bar(canvas, m_icons, m_frame.status, screen.x, now);
    m_toasts.draw(canvas, m_frame.toasts, toasts_top, screen.x, dt);
    m_chat.draw(canvas, m_frame, screen.y);
    m_list.draw(canvas, m_icons, m_frame, screen.x);
    if (canvas.failed())
    {
        m_broken = true;
        log_error("ui", "a HUD draw call didn't take its parameters; the co-op overlay is off");
    }
}

} // namespace gsscoop::game
