#include "LotteryShare.h"

#include "core/protocol/ActionMessages.h"
#include "core/ScopedSet.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/PlayerActions.h"
#include "LotteryMachine.h"

#include <format>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;
using core::LotteryButton;

constexpr const char* k_system = "lottery";

} // namespace

void LotteryShare::install(HookRegistry& hooks)
{
    for (std::uint8_t i = 0; i < core::k_lottery_buttons; ++i)
    {
        const auto button = static_cast<LotteryButton>(i);
        hooks.block(lottery_handler_path(button), k_system, [this, button](HookCall&) { return on_press(button); });
    }
    m_actions.handle(core::k_action_lottery_press,
                     [this](core::PlayerId from, core::NetId, std::span<const std::uint8_t> args) {
                         const auto button = core::lottery_button(args);
                         return button ? on_remote_press(from, *button)
                                       : core::ActionReply{core::ActionStatus::BadArgs, {}, std::nullopt};
                     });
}

void LotteryShare::routes(SyncRouter& router)
{
    router.on<core::LotteryScreenMsg>([this](SyncContext&, core::PlayerId, const core::LotteryScreenMsg& m) {
        if (m_running && !host())
        {
            m_host = m;
            m_poll.reset();
        }
    });
}

void LotteryShare::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_running = true;
}

void LotteryShare::stop()
{
    m_running = false;
    m_machine.reset();
    m_poll.reset();
    m_sent.reset();
    m_host.reset();
    m_shown.reset();
    m_presses.clear();
    m_replaying = false;
    m_warned_missing = false;
    m_forwarded = 0;
    m_replayed = 0;
    m_redraws = 0;
}

UObject* LotteryShare::machine(double now)
{
    return m_machine.get(now, [] { return lottery_machine(); });
}

bool LotteryShare::on_press(LotteryButton button)
{
    if (m_running && host() && !m_replaying)
    {
        m_poll.reset(); // the host's own press: the screen goes out on the next tick
    }
    if (!m_running || host() || m_replaying)
    {
        return false;
    }
    if (m_presses.size() < k_max_queued)
    {
        m_presses.push_back(button);
    }
    return true;
}

core::ActionReply LotteryShare::on_remote_press(core::PlayerId from, LotteryButton button)
{
    const char* name = core::lottery_button_name(button);
    UObject* found = machine(m_now);
    UObject* screen = found ? lottery_screen(found) : nullptr;
    if (!screen)
    {
        log_warn(k_system, std::format("player {} pressed {}, but there is no lottery machine here", from, name));
        return {core::ActionStatus::Denied, {}, std::nullopt};
    }
    if (!lottery_button_enabled(screen, button))
    {
        log_info(k_system, std::format("player {} pressed {}, which is disabled on the host's screen", from, name));
        return {core::ActionStatus::Denied, {}, std::nullopt};
    }
    const auto before = read_lottery(found);
    core::ScopedSet replaying(m_replaying, true);
    const bool ran = press_lottery_button(screen, button);
    replaying.restore();
    const auto after = read_lottery(found);
    ++m_replayed;
    log_info(k_system,
             std::format("player {} pressed {}; before: {}; after: {}", from, name,
                         before ? lottery_text(*before) : "unreadable", after ? lottery_text(*after) : "unreadable"));
    m_poll.reset();
    return {ran ? core::ActionStatus::Accepted : core::ActionStatus::Denied, {}, std::nullopt};
}

void LotteryShare::tick(SyncContext& ctx)
{
    m_now = ctx.now;
    if (!m_running || ctx.session.local_id() == core::k_no_player)
    {
        return;
    }
    if (host())
    {
        host_tick(ctx);
    }
    else
    {
        client_tick(ctx);
    }
}

void LotteryShare::host_tick(SyncContext& ctx)
{
    if (m_poll.waiting(ctx.now))
    {
        return;
    }
    m_poll.wait(ctx.now);
    UObject* found = machine(ctx.now);
    const auto now = found ? read_lottery(found) : std::nullopt;
    if (!now || now == m_sent)
    {
        return;
    }
    if (!m_sent || m_sent->state != now->state || m_sent->page != now->page)
    {
        log_info(k_system, "host machine: " + lottery_text(*now));
    }
    m_sent = now;
    ctx.out.broadcast(*now);
}

void LotteryShare::client_tick(SyncContext& ctx)
{
    for (const LotteryButton button : m_presses)
    {
        ++m_forwarded;
        const char* name = core::lottery_button_name(button);
        log_info(k_system, std::format("pressed {} on the lottery screen; the host's screen takes it", name));
        m_actions.request(ctx, core::k_action_lottery_press, core::k_no_entity,
                          core::Bytes{static_cast<std::uint8_t>(button)}, [name](const core::ActionOutcome& outcome) {
                              if (outcome.status != core::ActionStatus::Accepted)
                              {
                                  log_info(k_system, std::format("the host didn't take {} (status {})", name,
                                                                 static_cast<int>(outcome.status)));
                              }
                          });
    }
    m_presses.clear();
    if (!m_host || m_poll.waiting(ctx.now))
    {
        return;
    }
    m_poll.wait(ctx.now);
    UObject* found = machine(ctx.now);
    if (!found)
    {
        if (!std::exchange(m_warned_missing, true))
        {
            log_info(k_system, "the host has a lottery machine; waiting for this world's one");
        }
        return;
    }
    // Written every poll: this machine's own round timer keeps counting between the host's messages.
    write_lottery(found, *m_host);
    const core::LotteryRedraw what = core::lottery_redraw(m_shown, *m_host);
    if (!what.any())
    {
        return;
    }
    if (what.state || what.page)
    {
        log_info(k_system, "showing the host's machine: " + lottery_text(*m_host));
    }
    redraw_lottery(found, *m_host, what);
    write_lottery(found, *m_host); // the redraw's own SetLotteryParameters may have changed them
    m_shown = m_host;
    ++m_redraws;
}

void LotteryShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (m_running && m_sent)
    {
        ctx.out.to_player(id, *m_sent);
    }
}

std::string LotteryShare::dump() const
{
    if (!m_running || (m_forwarded == 0 && m_replayed == 0 && m_redraws == 0))
    {
        return {};
    }
    return std::format("lottery: {} presses sent, {} replayed, {} redraws", m_forwarded, m_replayed, m_redraws);
}

} // namespace gsscoop::game
