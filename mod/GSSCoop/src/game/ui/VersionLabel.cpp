#include "VersionLabel.h"

#include "common/Platform.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"
#include "game/engine/PropertyText.h"
#include "game/engine/ReplicaSpawn.h"
#include "MenuStyle.h"
#include "MenuWidgets.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/FProperty.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// FAnchorData
struct AnchorData
{
    std::array<float, 4> offsets; // left, top, then width and height when the anchors are a point
    std::array<float, 4> anchors; // minimum x, y, maximum x, y
    std::array<float, 2> alignment;
};
static_assert(sizeof(AnchorData) == 40);

// on a canvas slot only
const Prop<AnchorData> k_layout_data{L"LayoutData", Miss::Quiet};

// Where MainMenuContainerWidgetBP puts the game's version (VersionID): 5 px in from the bottom left corner.
constexpr AnchorData k_version_spot{{5.f, -5.f, 500.f, 12.f}, {0.f, 1.f, 0.f, 1.f}, {0.f, 1.f}};
constexpr float k_line_gap = 2.f;
constexpr int k_version_font_size = 8; // VersionID's, for when it can't be copied
constexpr const char* k_look_fields[] = {"Font", "ColorAndOpacity", "ShadowOffset", "ShadowColorAndOpacity"};
constexpr std::uint8_t k_collapsed = 1;          // ESlateVisibility
constexpr std::uint8_t k_hit_test_invisible = 3; // so it never takes a click from the menu
constexpr const char* k_pause_hook = "/Script/GSS2.GSSPlayerCharacter:SetPauseMenu";

using Look = std::vector<std::pair<const char*, std::string>>;

std::optional<std::string> read_field(UObject* obj, const char* name)
{
    FProperty* prop = obj ? find_property(obj, name) : nullptr;
    if (!prop)
    {
        return std::nullopt;
    }
    return export_text(prop, prop->ContainerPtrToValuePtr<void>(obj), obj);
}

void write_field(UObject* obj, const char* name, std::string_view text)
{
    if (FProperty* prop = obj ? find_property(obj, name) : nullptr)
    {
        import_text(prop, prop->ContainerPtrToValuePtr<void>(obj), text, obj);
    }
}

void show(UObject* label, const std::string& text)
{
    if (!label)
    {
        return;
    }
    set_text(label, platform::utf8_to_wide(text));
    FunctionCall visibility(label, STR("SetVisibility"));
    visibility.set("InVisibility", text.empty() ? k_collapsed : k_hit_test_invisible);
    visibility.invoke();
}

// A TextBlock at spot on menu's MenuCanvasPanel, drawn above the menu's own widgets; null if it can't be made.
UObject* add_label(UObject* menu, const AnchorData& spot, const Look& look, const std::string& text)
{
    UObject* canvas = field_object(menu, STR("MenuCanvasPanel"));
    UObject* label =
        canvas ? make_widget(field_object(menu, STR("WidgetTree")), STR("/Script/UMG.TextBlock")) : nullptr;
    if (!label)
    {
        return nullptr;
    }
    if (look.empty())
    {
        if (const auto font = read_field(label, "Font"))
        {
            write_field(label, "Font", with_font_size(*font, k_version_font_size));
        }
    }
    for (const auto& [name, value] : look)
    {
        write_field(label, name, value);
    }
    FunctionCall add(canvas, STR("AddChildToCanvas"));
    UObject* slot = add.set<UObject*>("Content", label) && add.invoke()
                        ? add.get<UObject*>("ReturnValue").value_or(nullptr)
                        : nullptr;
    FunctionCall layout(slot, STR("SetLayout"));
    if (!slot || !layout.set("InLayoutData", spot) || !layout.invoke())
    {
        remove_from_parent(label);
        return nullptr;
    }
    show(label, text);
    return label;
}

} // namespace

void VersionLabel::install(HookRegistry& hooks)
{
    hooks.post(k_pause_hook, "menu",
               [this](HookCall& call) { on_pause_menu(call.get<UObject*>("NewPauseMenu").value_or(nullptr)); });
}

void VersionLabel::attach_main_menu(UObject* overview)
{
    if (!overview || (m_main_menu.Get() == overview && m_main_label.Get()))
    {
        return;
    }
    AnchorData spot = k_version_spot;
    UObject* game_version = field_object(field_object(overview, STR("MainMenuWidget")), STR("VersionID"));
    if (game_version)
    {
        m_look.clear();
        for (const char* name : k_look_fields)
        {
            if (auto value = read_field(game_version, name))
            {
                m_look.emplace_back(name, std::move(*value));
            }
        }
        UObject* slot = field_object(game_version, STR("Slot"));
        const AnchorData* layout = k_layout_data.ptr(slot);
        if (layout && layout->anchors[1] == layout->anchors[3])
        {
            spot = *layout;
        }
    }
    spot.offsets[1] -= spot.offsets[3] + k_line_gap; // one line above the game's version
    m_main_menu = FWeakObjectPtr(overview);
    UObject* label = add_label(overview, spot, m_look, m_text);
    m_main_label = FWeakObjectPtr(label);
    if (!std::exchange(m_main_logged, true))
    {
        if (label)
        {
            log_info("menu", std::string("GSSCoop version shown in the main menu's bottom left corner") +
                                 (game_version ? "" : " (the game's own version text was not found)"));
        }
        else
        {
            log_warn("menu", "could not show the GSSCoop version on the main menu; the Co-op tab shows it");
        }
    }
}

void VersionLabel::on_pause_menu(UObject* container)
{
    UObject* menu = field_object(container, STR("IngameMenuOverviewWidgetBP"));
    if (!menu || (m_pause_menu.Get() == menu && m_pause_label.Get()))
    {
        return;
    }
    m_pause_menu = FWeakObjectPtr(menu);
    UObject* label = add_label(menu, k_version_spot, m_look, m_text);
    m_pause_label = FWeakObjectPtr(label);
    if (!std::exchange(m_pause_logged, true))
    {
        if (label)
        {
            log_info("menu", "GSSCoop version shown in the pause menu's bottom left corner");
        }
        else
        {
            log_warn("menu", "could not show the GSSCoop version on the pause menu");
        }
    }
}

void VersionLabel::set_text(std::string text)
{
    if (text == m_text)
    {
        return;
    }
    m_text = std::move(text);
    show(m_main_label.Get(), m_text);
    show(m_pause_label.Get(), m_text);
}

} // namespace gsscoop::game
