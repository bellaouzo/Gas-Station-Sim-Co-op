#include "ThiefShare.h"

#include "core/ScopedSet.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"
#include "game/players/LocalPlayer.h"

#include <cstdint>
#include <format>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "thief";
constexpr const char* k_note_class = "/Game/UI/UI_Brushes/Notification_Widget/WBP_MagazineThief.WBP_MagazineThief_C";
constexpr const char* k_line_class = "/Game/Blueprints/Vehicles/VehicleParts/BackMask/WBP_ThiefLoot.WBP_ThiefLoot_C";
constexpr const char* k_steal =
    "/Game/UI/UI_Brushes/Notification_Widget/WBP_MagazineThief.WBP_MagazineThief_C:StealProducts";
// What StealProducts plays for each line it lists.
constexpr const char* k_laugh =
    "/Game/Audio/VoiceOver/Dennis/Laughter/DennisLaughterWidget_Cue.DennisLaughterWidget_Cue";
constexpr std::uint8_t k_thief_warehouse = 0; // WBP_MagazineThief_C.ThiefType: Dennis and the warehouse
constexpr std::uint8_t k_state_normal = 0;    // ECharacterState::NORMAL, no minigame or UI

const Prop<std::uint8_t> k_thief_type{L"ThiefType"};
const Prop<UObject*> k_loot_box{L"LootScrollBoxToUse"};
const Prop<UObject*> k_denis_box{L"DenisLootScrollBox"};
const Prop<RawArray> k_slots{L"Slots"}; // UPanelWidget
const Prop<UObject*> k_content{L"Content"};
const Prop<std::int32_t> k_number{L"Number"};
const Prop<bool> k_thief_widget{L"ThiefWidget"};
const Prop<RawSoftPtr> k_item_icon{L"ItemIcon"};
const Prop<FName> k_item_name{L"Item_Name"};
const Prop<std::uint8_t> k_minigame_state{L"CharacterMinigameState"};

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

// The WBP_ThiefLoot_C lines StealProducts added to the note's loot box.
std::vector<core::ThiefItem> listed_loot(UObject* widget)
{
    std::vector<core::ThiefItem> out;
    UObject* box = k_loot_box.object(widget);
    const RawArray* slots = box ? k_slots.ptr(box) : nullptr;
    for (std::int32_t i = 0; slots && slots->data && i < slots->num; ++i)
    {
        auto* slot = reinterpret_cast<UObject**>(slots->data)[i];
        UObject* line = slot ? k_content.object(slot) : nullptr;
        if (!line || !is_a(line, L"WBP_ThiefLoot_C"))
        {
            continue;
        }
        const FName* name = k_item_name.ptr(line);
        const RawSoftPtr* icon = k_item_icon.ptr(line);
        core::ThiefItem item;
        item.name = name ? narrow(name->ToString()) : std::string();
        const std::string icon_path = icon ? narrow(soft_ptr_path(*icon)) : std::string();
        item.icon = icon_path == "None" ? std::string() : icon_path;
        item.amount = k_number.get(line).value_or(0);
        out.push_back(std::move(item));
    }
    return out;
}

std::string loot_text(const core::ThiefLootMsg& note)
{
    std::string text;
    for (const core::ThiefItem& item : note.items)
    {
        text += std::format("{}{} x {}", text.empty() ? "" : ", ", item.amount, item.name);
    }
    return text;
}

bool play_laugh(UObject* controller)
{
    UObject* sound = find_or_load_object(k_laugh);
    FunctionCall call(find_object_as<UObject>(STR("/Script/Engine.Default__GameplayStatics")), STR("PlaySound2D"));
    return sound && call.set<UObject*>("WorldContextObject", controller) && call.set<UObject*>("Sound", sound) &&
           call.set<float>("VolumeMultiplier", 1.0f) && call.set<float>("PitchMultiplier", 1.0f) && call.invoke();
}

} // namespace

void ThiefShare::install(HookRegistry& hooks)
{
    m_hooks = &hooks;
    hooks.post(k_steal, k_system, [this](HookCall& call) {
        if (m_running && m_role == core::Role::Host)
        {
            host_stole(call.self());
        }
    });
    m_steal_hook = hooks.block(k_steal, k_system, [this](HookCall& call) { return client_steal(call); });
}

void ThiefShare::routes(SyncRouter& router)
{
    router.on<core::ThiefLootMsg>(
        [this](SyncContext& ctx, core::PlayerId, const core::ThiefLootMsg& m) { on_loot(m, ctx.now); });
}

void ThiefShare::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
    m_show = ctx.role == core::Role::Client && ctx.suppressed;
}

void ThiefShare::stop()
{
    SyncSystem::stop();
    m_show = false;
    m_notes.clear();
    m_outgoing.clear();
    m_widget = FWeakObjectPtr();
    m_building = nullptr;
    m_sent = 0;
    m_shown = 0;
    m_dropped_logged = 0;
}

void ThiefShare::tick(SyncContext& ctx)
{
    for (const core::ThiefLootMsg& msg : m_outgoing)
    {
        ctx.out.broadcast(msg);
    }
    m_outgoing.clear();
}

void ThiefShare::dump_state(std::vector<std::string>& out, double) const
{
    if (!m_running || (m_sent == 0 && m_shown == 0 && m_notes.waiting() == 0))
    {
        return;
    }
    out.push_back(m_role == core::Role::Host
                      ? std::format("thief: {} notes sent", m_sent)
                      : std::format("thief: {} of the host's notes shown, {} waiting, {} dropped", m_shown,
                                    m_notes.waiting(), m_notes.dropped()));
}

// Host: StealProducts has taken the stock and listed it on its note.
void ThiefShare::host_stole(UObject* widget)
{
    if (k_thief_type.get(widget).value_or(k_thief_warehouse) != k_thief_warehouse)
    {
        return;
    }
    const auto note = core::thief_loot(listed_loot(widget));
    if (!note)
    {
        log_info(k_system, "the warehouse thief came and found nothing to take");
        return;
    }
    m_outgoing.push_back(*note);
    ++m_sent;
    log_info(k_system, std::format("the warehouse thief took {} items ({}); told the clients", core::thief_total(*note),
                                   loot_text(*note)));
}

// Client: stock is only ever taken on the host. The mod's own note reports a theft, so the widget stays
// open with the host's lines instead of closing itself after 0.2 s.
bool ThiefShare::client_steal(HookCall& call)
{
    if (!m_running || m_role != core::Role::Client)
    {
        return false;
    }
    if (call.self() != m_building)
    {
        log_warn(k_system, "a thief note of this game's own tried to take stock here; skipped, the host's decides");
        return true;
    }
    m_reported = call.set_out<bool>("Stealed1", true);
    return true;
}

void ThiefShare::on_loot(const core::ThiefLootMsg& msg, double now)
{
    if (!m_running || !m_show)
    {
        return;
    }
    if (!m_notes.push(msg, now))
    {
        log_warn(k_system, "the host's thief note came while too many wait here; dropped");
        return;
    }
    log_info(k_system, std::format("the host's warehouse thief took {} items ({}); the note shows once the player "
                                   "is free",
                                   core::thief_total(msg), loot_text(msg)));
}

// The note may only open once the block on StealProducts is in place, or the client's own would take stock.
bool ThiefShare::hook_ready()
{
    if (m_hooks && m_steal_hook && m_hooks->table().state(*m_steal_hook) == core::HookState::Active)
    {
        return true;
    }
    m_classes.load_class(k_note_class);
    return false;
}

bool ThiefShare::note_open() const
{
    UObject* widget = m_widget.Get();
    FunctionCall call(widget, STR("IsInViewport"));
    return widget && call.invoke() && call.get<bool>("ReturnValue").value_or(false);
}

void ThiefShare::update(UWorld*, UObject* pawn, double now)
{
    if (!m_running || !m_show || m_notes.waiting() == 0 || !pawn || !hook_ready())
    {
        return;
    }
    const bool free = k_minigame_state.get(pawn).value_or(k_state_normal) == k_state_normal;
    const auto note = m_notes.take(now, free, note_open());
    if (m_notes.dropped() > m_dropped_logged)
    {
        m_dropped_logged = m_notes.dropped();
        log_warn(k_system, "a host's thief note waited too long for the player here; dropped");
    }
    if (note && show(*note))
    {
        ++m_shown;
    }
}

bool ThiefShare::show(const core::ThiefLootMsg& note)
{
    UClass* cls = m_classes.load_class(k_note_class);
    UObject* controller = find_local_controller();
    UObject* widget = cls && controller ? create_widget(cls, controller) : nullptr;
    if (!widget || !k_thief_type.set(widget, k_thief_warehouse))
    {
        log_warn(k_system, "could not open the thief note here");
        return false;
    }
    m_reported = false;
    {
        // Construct runs inside AddToViewport and calls StealProducts (client_steal).
        core::ScopedSet building(m_building, widget);
        FunctionCall add(widget, STR("AddToViewport"));
        if (!add.set<std::int32_t>("ZOrder", 0) || !add.invoke())
        {
            log_warn(k_system, "could not open the thief note here (AddToViewport failed)");
            return false;
        }
    }
    if (!m_reported)
    {
        // It closes itself after 0.2 s and leaves the player stopped; its own Remove gives the controls back.
        FunctionCall(widget, STR("Remove")).invoke();
        log_warn(k_system, "the thief note here could not be kept open; closed it");
        return false;
    }
    m_widget = FWeakObjectPtr(widget);
    fill(widget, controller, note);
    play_laugh(controller);
    log_info(k_system, std::format("showed the host's thief note ({} lines)", note.items.size()));
    return true;
}

// What StealProducts adds for each slot it empties, with the host's lines.
void ThiefShare::fill(UObject* widget, UObject* controller, const core::ThiefLootMsg& note)
{
    UClass* cls = m_classes.load_class(k_line_class);
    UObject* box = k_denis_box.object(widget);
    std::size_t added = 0;
    for (const core::ThiefItem& item : note.items)
    {
        UObject* line = cls && box ? create_widget(cls, controller) : nullptr;
        if (!line || !k_number.set(line, item.amount))
        {
            break;
        }
        k_thief_widget.set(line, true);
        k_item_name.set(line, FName(widen(item.name).c_str(), FNAME_Add));
        // A new line's soft pointer holds no path string, so this replaces nothing that needs freeing.
        if (RawSoftPtr* icon = k_item_icon.ptr(line); icon && !item.icon.empty())
        {
            *icon = soft_ptr(widen(item.icon));
        }
        FunctionCall add(box, STR("AddChild"));
        if (add.set<UObject*>("Content", line) && add.invoke())
        {
            ++added;
        }
    }
    if (added < note.items.size())
    {
        log_warn(k_system,
                 std::format("the thief note here lists {} of the host's {} lines", added, note.items.size()));
    }
}

} // namespace gsscoop::game
