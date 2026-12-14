#include "RegisterStyleShare.h"

#include "CashDeskStyle.h"
#include "core/protocol/ActionMessages.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"
#include "game/PlayerActions.h"

#include <format>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "hammer";
constexpr const wchar_t* k_cash_desk = L"CashShop";
// The hammer's E on a register opens this menu (Hammer_BP:EditCashDesk); its Construct takes the register
// the player looks at, and confirming or leaving destroys it.
constexpr const char* k_menu_construct =
    "/Game/NewUI/GameplayWidgets/WBP_CashDesk_Widget.WBP_CashDesk_Widget_C:Construct";
constexpr const char* k_menu_destruct =
    "/Game/NewUI/GameplayWidgets/WBP_CashDesk_Widget.WBP_CashDesk_Widget_C:Destruct";

const Prop<UObject*> k_menu_register{L"CashShopRef"};

std::string describe(const core::RegisterStyle& s)
{
    return std::format("counter {}, colour {:.3f} {:.3f} {:.3f} {:.3f}", s.mesh, s.r, s.g, s.b, s.a);
}

} // namespace

void RegisterStyleShare::install(HookRegistry& hooks)
{
    m_actions.handle(core::k_action_set_register_style,
                     [this](core::PlayerId from, core::NetId desk, auto args) { return on_action(from, desk, args); });
    hooks.post(k_menu_construct, k_system, [this](HookCall& call) { menu_opened(call.self()); });
    hooks.post(k_menu_destruct, k_system, [this](HookCall&) { menu_closed(); });
}

void RegisterStyleShare::routes(SyncRouter& router)
{
    router.on<core::RegisterStyleMsg>(
        [this](SyncContext&, core::PlayerId, const core::RegisterStyleMsg& m) { on_state(m); });
}

void RegisterStyleShare::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
    m_running = check_style_layout(k_system);
}

void RegisterStyleShare::stop()
{
    m_running = false;
    m_sync.clear();
    m_open = FWeakObjectPtr();
    m_closed = FWeakObjectPtr();
    m_closed_at = 0.0;
    m_scan.reset();
    m_incoming.clear();
    m_sent = 0;
    m_made = 0;
    m_failed = 0;
}

void RegisterStyleShare::update(UWorld*, UObject*, double now)
{
    m_frame_now = now;
}

void RegisterStyleShare::menu_opened(UObject* widget)
{
    if (m_running)
    {
        m_open = FWeakObjectPtr(k_menu_register.object(widget));
    }
}

void RegisterStyleShare::menu_closed()
{
    if (!m_running)
    {
        return;
    }
    m_closed = m_open;
    m_closed_at = m_frame_now;
    m_open = FWeakObjectPtr();
    m_scan.reset();
}

bool RegisterStyleShare::open_here(core::NetId id, UObject* desk, double now)
{
    if (desk == m_open.Get())
    {
        m_sync.touched(id, now);
        return true;
    }
    // A menu opened and closed between two scans still counts as this player's.
    if (desk == m_closed.Get())
    {
        m_sync.touched(id, m_closed_at);
        m_closed = FWeakObjectPtr();
    }
    return false;
}

void RegisterStyleShare::tick(SyncContext& ctx)
{
    if (!m_running || ctx.session.local_id() == core::k_no_player)
    {
        return;
    }
    m_now = ctx.now;
    if (m_scan.waiting(ctx.now))
    {
        return;
    }
    m_scan.wait(ctx.now);
    for (core::NetId id : ctx.entities.ids_of_class(k_cash_desk))
    {
        UObject* desk = ctx.entities.actor(id);
        // The menu shows every counter and colour looked at, and puts the old one back when left; the
        // register is read once it is closed.
        if (!desk || open_here(id, desk, ctx.now))
        {
            continue;
        }
        const auto here = read_style(desk);
        if (!here)
        {
            continue;
        }
        if (m_sync.seen(id, *here, ctx.now))
        {
            report(ctx, id, desk, *here);
        }
        if (host())
        {
            take_incoming(ctx, id, desk, *here);
        }
        else
        {
            follow_host(id, desk, *here);
        }
    }
}

void RegisterStyleShare::report(SyncContext& ctx, core::NetId id, UObject* desk, const core::RegisterStyle& style)
{
    keep_shown_mesh(desk, style);
    ++m_sent;
    if (host())
    {
        ctx.out.broadcast(core::RegisterStyleMsg{id, style});
        log_info(k_system, std::format("this player changed register {} to {}; sent to everyone", id, describe(style)));
        return;
    }
    m_sync.on_host(id, style); // the host takes it, so it isn't put back
    m_actions.request(ctx, core::k_action_set_register_style, id, core::encode_style_arg(style),
                      [id](const core::ActionOutcome& outcome) {
                          if (outcome.status != core::ActionStatus::Accepted)
                          {
                              log_warn(k_system,
                                       std::format("the host didn't take the style of register {} (status {})", id,
                                                   static_cast<int>(outcome.status)));
                          }
                      });
    log_info(k_system,
             std::format("this player changed register {} to {}; asking the host to make it too", id, describe(style)));
}

bool RegisterStyleShare::apply(core::NetId id, UObject* desk, const core::RegisterStyle& style)
{
    m_sync.applying(id, m_now);
    std::string why;
    if (!write_style(desk, style, why))
    {
        ++m_failed;
        log_warn(k_system, std::format("could not give register {} {}: {}", id, describe(style), why));
        return false;
    }
    ++m_made;
    return true;
}

// Host: a client's style, once this player's menu doesn't have that register open.
void RegisterStyleShare::take_incoming(SyncContext& ctx, core::NetId id, UObject* desk, const core::RegisterStyle& here)
{
    auto it = m_incoming.find(id);
    if (it == m_incoming.end())
    {
        return;
    }
    const Incoming in = it->second;
    m_incoming.erase(it);
    if (!core::same_value(here, in.style) && !apply(id, desk, in.style))
    {
        ctx.out.to_player(in.from, core::RegisterStyleMsg{id, here});
        return;
    }
    ctx.out.broadcast_except(in.from, core::RegisterStyleMsg{id, in.style}, core::Channel::Reliable);
    log_info(k_system, std::format("player {} changed register {} to {}; made here and sent to the others", in.from, id,
                                   describe(in.style)));
}

void RegisterStyleShare::follow_host(core::NetId id, UObject* desk, const core::RegisterStyle& here)
{
    if (const auto style = m_sync.due(id, here); style && apply(id, desk, *style))
    {
        m_sync.made(id);
        log_info(k_system, std::format("register {} has the host's {} (had {})", id, describe(*style), describe(here)));
    }
}

void RegisterStyleShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (!m_running)
    {
        return;
    }
    std::size_t sent = 0;
    for (core::NetId desk_id : ctx.entities.ids_of_class(k_cash_desk))
    {
        UObject* desk = ctx.entities.actor(desk_id);
        if (const auto style = desk ? read_style(desk) : std::nullopt)
        {
            ctx.out.to_player(id, core::RegisterStyleMsg{desk_id, *style});
            ++sent;
        }
    }
    log_info(k_system, std::format("sent player {} the styles of {} registers", id, sent));
}

core::ActionReply RegisterStyleShare::on_action(core::PlayerId from, core::NetId desk,
                                                std::span<const std::uint8_t> data)
{
    const auto style = m_running && desk != core::k_no_entity ? core::decode_style_arg(data) : std::nullopt;
    if (!style)
    {
        return core::ActionReply{core::ActionStatus::BadArgs, {}, {}};
    }
    m_incoming[desk] = Incoming{from, *style};
    m_scan.reset();
    return core::ActionReply{};
}

void RegisterStyleShare::on_state(const core::RegisterStyleMsg& msg)
{
    if (!m_running || host())
    {
        return;
    }
    const auto before = m_sync.host_value(msg.cash_desk);
    m_sync.on_host(msg.cash_desk, msg.style);
    m_scan.reset();
    if (!before || !core::same_value(*before, msg.style))
    {
        log_info(k_system, std::format("the host's register {} has {}", msg.cash_desk, describe(msg.style)));
    }
}

std::string RegisterStyleShare::dump() const
{
    if (!m_running)
    {
        return {};
    }
    return std::format("register styles: {} changes sent, {} made here, {} failed, {} registers followed from the host",
                       m_sent, m_made, m_failed, m_sync.host_count());
}

} // namespace gsscoop::game
