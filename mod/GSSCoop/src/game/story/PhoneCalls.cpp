#include "PhoneCalls.h"

#include "core/ScopedSet.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"
#include "game/players/LocalPlayer.h"

#include <algorithm>
#include <cstring>
#include <format>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "quests";
constexpr const char* k_widget_class = "/Game/UI/OneTimeWidget/WBP_PhoneNotification.WBP_PhoneNotification_C";
constexpr const char* k_calls_asset = "/Game/UI/UI_Brushes/phone_notifications/DA_PhoneCallsInfo.DA_PhoneCallsInfo";

// The native objective may give the widget its call type just after AddToViewport, so it is read a moment later.
constexpr double k_read_after = 0.2;
constexpr double k_read_until = 2.0;

// UPhoneNotificationWidget
const Prop<std::uint8_t> k_call_type{L"CallType"};
const Prop<bool> k_shelf_anim{L"bShowUncleShelfeAnimation"};
// UPhoneCallInfoDataAsset.PhoneCalls, FPhoneCallInfo: Type, then the CallCue soft pointer
constexpr std::size_t k_call_cue = 0x30;
const ArrayLayout k_calls{L"PhoneCalls", 0x70, {{L"Type", 0x0, 1}, {L"CallCue", k_call_cue, sizeof(RawSoftPtr)}}};
// APhoneBooth
const Prop<UObject*> k_ringing_audio{L"RingingAudio"};

UObject* gameplay_statics()
{
    return find_object_as<UObject>(STR("/Script/Engine.Default__GameplayStatics"));
}

UObject* create_widget(UClass* cls, UObject* controller)
{
    auto* library = find_object_as<UObject>(STR("/Script/UMG.Default__WidgetBlueprintLibrary"));
    FunctionCall create(library, STR("Create"));
    if (!create.set<UObject*>("WorldContextObject", controller) || !create.set<UObject*>("WidgetType", cls) ||
        !create.set<UObject*>("OwningPlayer", controller) || !create.invoke())
    {
        return nullptr;
    }
    return create.get<UObject*>("ReturnValue").value_or(nullptr);
}

} // namespace

void PhoneCalls::reset()
{
    m_seen.clear();
    m_singletons.clear();
    m_showing = false;
}

void PhoneCalls::shown(UObject* widget, double now)
{
    if (!m_showing && widget)
    {
        m_seen.push_back({FWeakObjectPtr(widget), now});
    }
}

std::vector<PhoneCalls::Call> PhoneCalls::take_answered(double now)
{
    std::vector<Call> calls;
    std::erase_if(m_seen, [&](const Seen& seen) {
        if (now - seen.at < k_read_after)
        {
            return false;
        }
        UObject* widget = seen.widget.Get();
        const auto type = widget ? k_call_type.get(widget) : std::nullopt;
        if (type && core::valid_phone_call(*type))
        {
            calls.push_back({*type, k_shelf_anim.get(widget).value_or(false)});
            return true;
        }
        if (widget && now - seen.at < k_read_until)
        {
            return false;
        }
        log_warn(k_system, "a phone call widget closed or never got its call type; the other players won't get it");
        return true;
    });
    return calls;
}

bool PhoneCalls::play(const Call& call, double now)
{
    stop_ringing(now);
    const bool shown = show_widget(call) != nullptr;
    const bool heard = play_voice(call.type);
    if (shown || heard)
    {
        ++m_played;
    }
    log_info(k_system, std::format("played another player's phone call {} here (widget {}, voice {})", call.type,
                                   shown ? "shown" : "missing", heard ? "playing" : "missing"));
    return shown;
}

std::optional<std::uint8_t> PhoneCalls::closed_by_player(UObject* widget) const
{
    const auto type = m_closing || !widget ? std::nullopt : k_call_type.get(widget);
    if (!type || !core::valid_phone_call(*type))
    {
        return std::nullopt;
    }
    return type;
}

std::size_t PhoneCalls::close(std::uint8_t type)
{
    std::vector<UObject*> widgets;
    find_all_of(L"WBP_PhoneNotification_C", widgets);
    std::size_t closed = 0;
    for (UObject* widget : widgets)
    {
        if (!live_instance(widget) || k_call_type.get(widget) != type)
        {
            continue;
        }
        FunctionCall shown(widget, STR("IsInViewport"));
        if (!shown.invoke() || !shown.get<bool>("ReturnValue").value_or(false))
        {
            continue;
        }
        // The widget's own close: the uncle's shelf animation if it has one, then RemoveFromParent.
        core::ScopedSet closing(m_closing, true);
        FunctionCall esc(widget, STR("AtEscClick"));
        if (esc.invoke())
        {
            ++closed;
        }
    }
    log_info(k_system, closed > 0 ? std::format("another player closed phone call {}; closed it here", type)
                                  : std::format("another player closed phone call {}; it isn't open here", type));
    return closed;
}

UObject* PhoneCalls::show_widget(const Call& call)
{
    UClass* cls = m_classes.load_class(k_widget_class);
    UObject* controller = find_local_controller();
    UObject* widget = cls && controller ? create_widget(cls, controller) : nullptr;
    if (!widget || !k_call_type.set(widget, call.type))
    {
        if (!m_logged_widget)
        {
            m_logged_widget = true;
            log_warn(k_system, "could not open the phone call widget here; other players' calls show no text");
        }
        return nullptr;
    }
    k_shelf_anim.set(widget, call.shelf_anim);
    // Construct fills the text from CallType, as for the game's own call.
    core::ScopedSet showing(m_showing, true);
    FunctionCall add(widget, STR("AddToViewport"));
    const bool added = add.set<std::int32_t>("ZOrder", 0) && add.invoke();
    return added ? widget : nullptr;
}

bool PhoneCalls::play_voice(std::uint8_t type)
{
    const std::string path = voice_path(type);
    UObject* sound = path.empty() ? nullptr : find_or_load_object(path);
    UObject* context = find_local_controller();
    FunctionCall call(gameplay_statics(), STR("PlaySound2D"));
    const bool played = sound && context && call.set<UObject*>("WorldContextObject", context) &&
                        call.set<UObject*>("Sound", sound) && call.set<float>("VolumeMultiplier", 1.0f) &&
                        call.set<float>("PitchMultiplier", 1.0f) && call.invoke();
    if (!played && !m_logged_voice)
    {
        m_logged_voice = true;
        log_warn(k_system, std::format("could not play phone call {}'s voice here ({})", type,
                                       path.empty() ? "not in DA_PhoneCallsInfo" : path));
    }
    return played;
}

std::string PhoneCalls::voice_path(std::uint8_t type)
{
    UObject* asset = find_or_load_object(k_calls_asset);
    const RawArray* calls = k_calls.array(asset);
    for (std::int32_t i = 0; calls && i < calls->num; ++i)
    {
        const std::uint8_t* entry = k_calls.entry(*calls, i);
        if (entry[0] != type)
        {
            continue;
        }
        RawSoftPtr cue;
        std::memcpy(&cue, entry + k_call_cue, sizeof(cue));
        return narrow(soft_ptr_path(cue));
    }
    return {};
}

std::optional<bool> PhoneCalls::booth_playing(double now)
{
    UObject* audio = k_ringing_audio.object(m_singletons.find(L"PhoneBooth", now));
    FunctionCall call(audio, STR("IsPlaying"));
    if (!call.invoke())
    {
        return std::nullopt;
    }
    return call.get<bool>("ReturnValue");
}

bool PhoneCalls::start_ringing(double now)
{
    return booth_call(STR("StartRinging"), now);
}

bool PhoneCalls::stop_ringing(double now)
{
    return booth_call(STR("StopRinging"), now);
}

bool PhoneCalls::booth_call(const wchar_t* function, double now)
{
    FunctionCall call(m_singletons.find(L"PhoneBooth", now), function);
    return call.invoke();
}

} // namespace gsscoop::game
