#include "LoanBikerShare.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"

#include <cstdint>
#include <format>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "loan";
constexpr const char* k_biker_class = "/Game/Blueprints/Events/EventsDisplay/DE_LoanBiker.DE_LoanBiker_C";
constexpr const char* k_biker_init =
    "/Game/Blueprints/Events/EventsDisplay/DE_LoanBiker.DE_LoanBiker_C:InitializeEventDisplay";
constexpr const char* k_biker_finish =
    "/Game/Blueprints/Events/EventsDisplay/DE_LoanBiker.DE_LoanBiker_C:FinishEventDisplay";
constexpr const char* k_biker_graph =
    "/Game/Blueprints/Events/EventsDisplay/DE_LoanBiker.DE_LoanBiker_C:ExecuteUbergraph_DE_LoanBiker";
constexpr const char* k_get_credits = "/Script/GSS2.GSSPlayerState:GetCredits";
constexpr const char* k_thief_class = "/Game/UI/UI_Brushes/Notification_Widget/WBP_MagazineThief.WBP_MagazineThief_C";
constexpr const wchar_t* k_biker_name = STR("DE_LoanBiker_C");
// Its FinishEvent sends the biker when the credits are still negative.
constexpr const wchar_t* k_loan_event_name = STR("Event_LoanPrologueEnd_C");
// Where the biker's graph goes on once BikerDecals has loaded after the sequence: PayLoan, the -100
// popularity and a 1 s Delay before the thief widget and AddCredits (build 22000268).
constexpr std::int32_t k_pay_entry = 268;
constexpr std::uint8_t k_thief_biker = 1; // WBP_MagazineThief_C.ThiefType

// WBP_MagazineThief_C
const Prop<std::uint8_t> k_thief_type{L"ThiefType"};
const Prop<float> k_money_took{L"MoneyTook"};

std::optional<float> read_credits(UObject* state)
{
    FunctionCall call(state, STR("GetCredits"));
    if (!call.valid() || !call.invoke())
    {
        return std::nullopt;
    }
    return call.get<float>("ReturnValue");
}

// What the biker shows once its payment is done, as its own graph makes it.
bool show_thief(ReplicaSpawner& classes, UObject* biker, float taken)
{
    UClass* cls = classes.load_class(k_thief_class);
    auto* library = find_object_as<UObject>(STR("/Script/UMG.Default__WidgetBlueprintLibrary"));
    FunctionCall create(library, STR("Create"));
    if (!cls || !create.set<UObject*>("WorldContextObject", biker) || !create.set<UObject*>("WidgetType", cls) ||
        !create.invoke())
    {
        return false;
    }
    UObject* widget = create.get<UObject*>("ReturnValue").value_or(nullptr);
    std::uint8_t* type = k_thief_type.ptr(widget);
    float* took = k_money_took.ptr(widget);
    if (!type || !took)
    {
        return false;
    }
    *type = k_thief_biker;
    *took = taken;
    FunctionCall add(widget, STR("AddToViewport"));
    return add.valid() && add.invoke();
}

} // namespace

void LoanBikerShare::install(HookRegistry& hooks)
{
    hooks.pre(k_biker_init, k_system, [this](HookCall& call) {
        if (host())
        {
            host_started();
        }
        else if (client())
        {
            client_init(call.self());
        }
    });
    hooks.pre(k_biker_finish, k_system, [this](HookCall& call) {
        if (client() && call.self() == m_ours.Get() && m_scene.finished())
        {
            log_info(k_system, "the loan biker scene finished here");
        }
    });
    hooks.on(k_biker_graph, k_system, [this](HookCall&) { host_ran(false); }, [this](HookCall&) { host_ran(true); });
    hooks.block(k_biker_graph, k_system, [this](HookCall& call) { return block_pay(call); });
    hooks.post(k_get_credits, k_system, [this](HookCall& call) { on_credits(call); });
}

void LoanBikerShare::routes(SyncRouter& router)
{
    router.on<core::LoanBikerMsg>(
        [this](SyncContext& ctx, core::PlayerId, const core::LoanBikerMsg& m) { on_biker(m, ctx.now); });
}

void LoanBikerShare::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
    m_now = ctx.now;
}

void LoanBikerShare::stop()
{
    SyncSystem::stop();
    m_singletons.clear();
    m_host.reset();
    m_scene.reset();
    m_ours = FWeakObjectPtr();
    m_outgoing.clear();
    m_money_before.reset();
}

void LoanBikerShare::update(UWorld*, UObject*, double now)
{
    m_now = now;
    if (!client())
    {
        return;
    }
    if (m_scene.expire(now))
    {
        log_warn(k_system, "the host's loan biker scene did not start or end here in time; let go");
    }
    if (m_scene.take_add())
    {
        add_biker();
    }
    if (m_scene.take_widget(now))
    {
        end_scene();
    }
}

void LoanBikerShare::tick(SyncContext& ctx)
{
    m_now = ctx.now;
    for (const core::LoanBikerMsg& msg : m_outgoing)
    {
        ctx.out.broadcast(msg);
    }
    m_outgoing.clear();
}

std::string LoanBikerShare::dump() const
{
    if (!m_running || (m_played == 0 && !m_scene.playing()))
    {
        return {};
    }
    return std::format("loan biker: {} of the host's scenes played here{}", m_played,
                       m_scene.playing() ? ", one playing now" : "");
}

void LoanBikerShare::host_started()
{
    const auto credits = read_credits(m_wallet.player_state(m_now));
    const auto msg = credits ? m_host.started(*credits) : std::nullopt;
    if (!msg)
    {
        log_info(k_system, std::format("the loan biker came with nothing owed (credits {:.2f}); it leaves at once",
                                       credits.value_or(0.f)));
        return;
    }
    m_outgoing.push_back(*msg);
    log_info(k_system,
             std::format("the loan biker came for the debt of {:.2f}; the clients play the scene too", msg->amount));
}

// The host's biker pays in one run of its graph; the wallet read around each run shows how much it took.
void LoanBikerShare::host_ran(bool after)
{
    if (!host() || !m_host.active())
    {
        return;
    }
    if (!after)
    {
        m_money_before = m_wallet.read(m_now);
        return;
    }
    const auto before = std::exchange(m_money_before, std::nullopt);
    const auto now = m_wallet.read(m_now);
    const auto msg = before && now ? m_host.ran(*before, *now) : std::nullopt;
    if (msg)
    {
        m_outgoing.push_back(*msg);
        log_info(k_system, std::format("the loan biker took {:.2f} from the wallet; told the clients", msg->amount));
    }
}

void LoanBikerShare::on_biker(const core::LoanBikerMsg& msg, double now)
{
    if (!client())
    {
        return;
    }
    m_now = now;
    if (msg.step == core::LoanBikerStep::Paid)
    {
        m_scene.paid(msg.amount);
        log_info(k_system, std::format("the host's loan biker took {:.2f} from the shared wallet", msg.amount));
        return;
    }
    if (!m_scene.request(msg.amount, now))
    {
        log_warn(k_system, "the loan biker scene started on the host, but one is still playing here; skipped");
        return;
    }
    log_info(k_system,
             std::format("the loan biker scene started on the host (debt {:.2f}); playing it here", msg.amount));
}

void LoanBikerShare::add_biker()
{
    UClass* cls = m_classes.load_class(k_biker_class);
    FunctionCall call(m_singletons.find(STR("GSSGameState"), m_now), STR("AddEventDisplay"));
    if (!cls || !call.set<UObject*>("NewEventDisplay", cls) || !call.invoke())
    {
        log_warn(k_system, "could not start the loan biker scene here (AddEventDisplay failed)");
    }
}

void LoanBikerShare::client_init(UObject* biker)
{
    if (m_scene.init(m_now) == core::BikerScene::Init::Ours)
    {
        m_ours = FWeakObjectPtr(biker);
        ++m_played;
        log_info(k_system, "this game's loan biker plays the host's scene; the money stays the host's");
        return;
    }
    // A biker of this game's own: it reads no debt below and leaves at once.
    log_info(k_system, "this game sent a loan biker of its own; it leaves at once, the host's decides");
}

// Every biker here reads what BikerScene says instead of the credits, and the loan event's FinishEvent
// reads 0 so this game never sends one itself. The mod's own reads come through ProcessEvent with no caller.
void LoanBikerShare::on_credits(HookCall& call)
{
    UObject* caller = client() ? call.caller_self() : nullptr;
    if (!caller)
    {
        return;
    }
    if (is_a(caller, k_biker_name))
    {
        call.set_return(m_scene.credits_read(caller == m_ours.Get()));
    }
    else if (is_a(caller, k_loan_event_name))
    {
        call.set_return(0.f);
    }
}

// PayLoan and the popularity loss are the host's; the scene goes on from the thief widget (end_scene).
bool LoanBikerShare::block_pay(HookCall& call)
{
    if (!client() || call.get<std::int32_t>("EntryPoint").value_or(-1) != k_pay_entry)
    {
        return false;
    }
    if (call.self() == m_ours.Get() && m_scene.pay_reached(m_now))
    {
        log_info(k_system, "the loan biker scene reached its payment; skipped here, the host's takes the money");
    }
    else
    {
        log_warn(k_system, "a loan biker of this game reached its payment; skipped");
    }
    return true;
}

// Done here instead of by the skipped graph: the thief widget, then SetLeftTime(0), which ends the display.
void LoanBikerShare::end_scene()
{
    UObject* biker = m_ours.Get();
    if (!biker)
    {
        log_warn(k_system, "the loan biker was gone before its scene ended here");
        return;
    }
    const float taken = m_scene.taken(m_wallet.read(m_now), read_credits(m_wallet.player_state(m_now)));
    if (!show_thief(m_classes, biker, taken))
    {
        log_warn(k_system, "could not show the loan biker's note here");
    }
    FunctionCall end(biker, STR("SetLeftTime"));
    if (!end.set<float>("NewLeftTime", 0.f) || !end.invoke())
    {
        log_warn(k_system, "could not end the loan biker scene here (SetLeftTime failed)");
        return;
    }
    log_info(k_system, std::format("the loan biker scene ended here; it showed {:.2f} taken", taken));
}

} // namespace gsscoop::game
