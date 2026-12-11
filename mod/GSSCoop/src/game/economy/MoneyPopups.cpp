#include "MoneyPopups.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/players/LocalPlayer.h"

#include <format>
#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "economy";
constexpr const char* k_widget_class = "/Game/UI/NPC_MONEY_WIDGET.NPC_MONEY_WIDGET_C";
constexpr const char* k_construct = "/Game/UI/NPC_MONEY_WIDGET.NPC_MONEY_WIDGET_C:Construct";

UObject* create_widget(UClass* cls, UObject* controller)
{
    auto* library = UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr,
                                                               STR("/Script/UMG.Default__WidgetBlueprintLibrary"));
    FunctionCall create(library, STR("Create"));
    if (!create.set<UObject*>("WorldContextObject", controller) || !create.set<UObject*>("WidgetType", cls) ||
        !create.set<UObject*>("OwningPlayer", controller) || !create.invoke())
    {
        return nullptr;
    }
    return create.get<UObject*>("ReturnValue").value_or(nullptr);
}

} // namespace

void MoneyPopups::install(HookRegistry& hooks)
{
    hooks.post(k_construct, k_system, [this](HookCall& call) { on_shown(call); });
}

void MoneyPopups::routes(SyncRouter& router)
{
    router.on<core::MoneyPopupMsg>([this](SyncContext&, core::PlayerId, const core::MoneyPopupMsg& m) {
        if (m_running && m_role == core::Role::Client && m_incoming.size() < k_max_queued)
        {
            m_incoming.push_back(m);
        }
    });
}

void MoneyPopups::stop()
{
    SyncSystem::stop();
    m_outgoing.clear();
    m_incoming.clear();
}

void MoneyPopups::update(UWorld*, UObject*, double)
{
    for (const core::MoneyPopupMsg& popup : m_incoming)
    {
        if (show(popup))
        {
            ++m_shown;
        }
    }
    m_incoming.clear();
}

void MoneyPopups::tick(SyncContext& ctx)
{
    for (const core::MoneyPopupMsg& popup : m_outgoing)
    {
        ctx.out.broadcast(popup);
    }
    m_outgoing.clear();
}

void MoneyPopups::on_shown(HookCall& call)
{
    if (!m_running || m_role != core::Role::Host || m_outgoing.size() >= k_max_queued)
    {
        return;
    }
    UObject* widget = call.self();
    const auto* money = widget->GetValuePtrByPropertyNameInChain<float>(STR("SetMoney"));
    const auto* task = widget->GetValuePtrByPropertyNameInChain<UObject*>(STR("TaskClass"));
    const auto* economy = widget->GetValuePtrByPropertyNameInChain<std::uint8_t>(STR("EconomyDetailed"));
    if (!money)
    {
        return;
    }
    core::MoneyPopupMsg popup{*money, task && *task ? narrow((*task)->GetPathName()) : std::string{},
                              economy ? *economy : std::uint8_t{}};
    if (!popup.valid())
    {
        popup.task.clear();
        popup.economy = 0;
    }
    if (popup.valid())
    {
        m_outgoing.push_back(std::move(popup));
    }
}

bool MoneyPopups::show(const core::MoneyPopupMsg& popup)
{
    UClass* cls = m_classes.load_class(k_widget_class);
    UObject* controller = find_local_controller();
    UObject* widget = cls && controller ? create_widget(cls, controller) : nullptr;
    if (!widget)
    {
        if (!m_logged_failure)
        {
            m_logged_failure = true;
            log_warn(k_system, "could not make the money popup here; the host's sales show no +$");
        }
        return false;
    }
    // Set before AddToViewport, which runs the widget's Construct, as the game's own Create node does.
    if (auto* money = widget->GetValuePtrByPropertyNameInChain<float>(STR("SetMoney")))
    {
        *money = popup.money;
    }
    if (auto* task = widget->GetValuePtrByPropertyNameInChain<UObject*>(STR("TaskClass")))
    {
        *task = popup.task.empty() ? nullptr : static_cast<UObject*>(m_classes.load_class(popup.task));
    }
    if (auto* economy = widget->GetValuePtrByPropertyNameInChain<std::uint8_t>(STR("EconomyDetailed")))
    {
        *economy = popup.economy;
    }
    FunctionCall add(widget, STR("AddToViewport"));
    return add.set<std::int32_t>("ZOrder", 0) && add.invoke();
}

std::string MoneyPopups::dump() const
{
    return m_shown == 0 ? std::string{} : std::format("money popups: {} of the host's shown", m_shown);
}

} // namespace gsscoop::game
