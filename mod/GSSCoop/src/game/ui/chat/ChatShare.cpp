#include "ChatShare.h"

#include "common/Platform.h"
#include "game/engine/Log.h"
#include "platform/Config.h"
#include "platform/KeyBinds.h"

#include <format>
#include <utility>

namespace gsscoop::game
{
namespace
{

constexpr const char* k_system = "chat";

const char* refusal_text(core::ChatRefusal reason)
{
    switch (reason)
    {
    case core::ChatRefusal::TooFast:
        return "Slow down: that line wasn't sent";
    case core::ChatRefusal::Empty:
        return "That line had nothing to send";
    }
    return "The host didn't pass that line on";
}

} // namespace

void ChatShare::routes(SyncRouter& router)
{
    router.on<core::ChatSayMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::ChatSayMsg& m) { on_say(ctx, from, m); });
    router.on<core::ChatLineMsg>(
        [this](SyncContext& ctx, core::PlayerId, const core::ChatLineMsg& m) { on_line(ctx, m); });
    router.on<core::ChatRefusedMsg>(
        [this](SyncContext& ctx, core::PlayerId, const core::ChatRefusedMsg& m) { on_refused(ctx, m); });
}

void ChatShare::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
    m_now = ctx.now;
    m_sent = m_passed = m_refused = 0;
    m_told_broken = false;
    m_players.reset();
}

void ChatShare::stop()
{
    m_box.close();
    m_log.clear();
    m_limit.clear();
    m_roster.clear();
    m_names.clear();
    m_open_key.reset();
    m_typed.clear();
    m_running = false;
}

void ChatShare::detach()
{
    m_box.forget();
}

bool ChatShare::shown() const
{
    return m_config.show_chat;
}

void ChatShare::request_open(const platform::KeyChord& key)
{
    if (!m_running || !shown() || m_box.is_open())
    {
        return;
    }
    if (m_box.broken())
    {
        if (!std::exchange(m_told_broken, true))
        {
            notice("The chat box can't open in this game version; the log says why", m_now);
        }
        return;
    }
    m_open_key = key;
}

void ChatShare::update(RC::Unreal::UWorld*, RC::Unreal::UObject* pawn, double now)
{
    if (!m_running)
    {
        return;
    }
    m_now = now;
    const auto held = [](int key) { return platform::key_held(key); };
    if (m_open_key && !platform::chord_held(*m_open_key, held))
    {
        m_open_key.reset();
        if (pawn && !m_box.open())
        {
            log_verbose(k_system, "the chat box didn't open: a game menu has the input or the HUD is hidden");
        }
    }
    const auto step = m_box.tick();
    if (step.outcome == ChatBox::Outcome::Sent)
    {
        m_typed.push_back(platform::wide_to_utf8(step.text));
    }
}

void ChatShare::tick(SyncContext& ctx)
{
    if (!m_running)
    {
        m_typed.clear();
        return;
    }
    m_now = ctx.now;
    if (m_players.due(ctx.now))
    {
        follow_players(ctx);
    }
    for (const auto& typed : m_typed)
    {
        say(ctx, typed);
    }
    m_typed.clear();
}

void ChatShare::say(SyncContext& ctx, const std::string& typed)
{
    std::string text = core::clean_chat_text(typed);
    if (text.empty())
    {
        return;
    }
    ++m_sent;
    if (ctx.role != core::Role::Host)
    {
        log_verbose(k_system, std::format("this player sent a line ({} bytes)", text.size()));
        const core::ChatSayMsg msg{std::move(text)};
        ctx.out.to_host(msg);
        return;
    }
    const core::PlayerId self = ctx.session.local_id();
    if (!m_limit.allow(self, ctx.now))
    {
        ++m_refused;
        notice(refusal_text(core::ChatRefusal::TooFast), ctx.now);
        return;
    }
    pass_on(ctx, self, std::move(text));
}

void ChatShare::on_say(SyncContext& ctx, core::PlayerId from, const core::ChatSayMsg& msg)
{
    if (!m_running || !ctx.session.has_player(from))
    {
        return;
    }
    std::string text = core::clean_chat_text(msg.text);
    const auto refuse = [&](core::ChatRefusal reason) {
        ++m_refused;
        ctx.out.to_player(from, core::ChatRefusedMsg{reason});
    };
    if (text.empty())
    {
        refuse(core::ChatRefusal::Empty);
        return;
    }
    if (!m_limit.allow(from, ctx.now))
    {
        log_info(k_system, std::format("player {} sends lines too fast; held one back", from));
        refuse(core::ChatRefusal::TooFast);
        return;
    }
    pass_on(ctx, from, std::move(text));
}

void ChatShare::pass_on(SyncContext& ctx, core::PlayerId sender, std::string text)
{
    const core::ChatLineMsg line{sender, std::move(text)};
    ctx.out.broadcast(line);
    ++m_passed;
    log_info(k_system, std::format("{} (player {}) said a line of {} bytes; passed to everyone", name_of(sender),
                                   sender, line.text.size()));
    add(sender, line.text, ctx.now);
}

void ChatShare::on_line(SyncContext& ctx, const core::ChatLineMsg& msg)
{
    std::string text = core::clean_chat_text(msg.text);
    if (!m_running || text.empty())
    {
        return;
    }
    ++m_passed;
    log_verbose(k_system, std::format("a line from player {} ({} bytes)", msg.sender, text.size()));
    add(msg.sender, std::move(text), ctx.now);
}

void ChatShare::on_refused(SyncContext& ctx, const core::ChatRefusedMsg& msg)
{
    if (!m_running)
    {
        return;
    }
    ++m_refused;
    log_info(k_system, "the host held back this player's line");
    notice(refusal_text(msg.reason), ctx.now);
}

void ChatShare::follow_players(SyncContext& ctx)
{
    std::vector<std::pair<core::PlayerId, std::string>> players;
    for (const auto& p : ctx.session.players())
    {
        players.emplace_back(p.id, p.name);
        m_names[p.id] = p.name;
    }
    for (const auto& change : m_roster.update(players))
    {
        notice(change.name + (change.joined ? " joined" : " left"), ctx.now);
    }
}

void ChatShare::on_left(SyncContext&, core::PlayerId id)
{
    m_limit.forget(id);
}

void ChatShare::add(core::PlayerId sender, std::string text, double now)
{
    m_log.add({sender, name_of(sender), std::move(text), now});
}

void ChatShare::notice(std::string text, double now)
{
    m_log.add({core::k_no_player, {}, std::move(text), now});
}

std::string ChatShare::name_of(core::PlayerId id) const
{
    const auto it = m_names.find(id);
    return it != m_names.end() ? it->second : std::format("Player {}", id);
}

std::vector<core::ChatLineView> ChatShare::lines(double now) const
{
    if (!m_running || !shown())
    {
        return {};
    }
    return m_log.visible(now, m_box.is_open());
}

std::string ChatShare::dump() const
{
    return std::format("chat: {} sent, {} shown from the host, {} held back, {} in the history{}", m_sent, m_passed,
                       m_refused, m_log.size(), m_box.is_open() ? ", box open" : "");
}

} // namespace gsscoop::game
