#include "StyleShare.h"

#include "game/engine/Log.h"
#include "game/ui/hud/HudStyle.h"
#include "platform/Config.h"
#include "PuppetManager.h"

#include <format>
#include <utility>

namespace gsscoop::game
{
namespace
{

constexpr const char* k_system = "players";

bool same_choice(const core::StyleChoiceMsg& a, const core::StyleChoiceMsg& b)
{
    return a.colour == b.colour && a.body == b.body;
}

std::string describe(const std::vector<core::PlayerStyle>& styles)
{
    std::string text;
    for (const auto& s : styles)
    {
        text += std::format("{}player {} {}, {}", text.empty() ? "" : "; ", s.id, core::colour_name(s.colour),
                            core::body_name(s.body));
    }
    return text.empty() ? std::string("nobody") : text;
}

} // namespace

void StyleShare::routes(SyncRouter& router)
{
    router.on<core::StyleChoiceMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::StyleChoiceMsg& m) { on_choice(ctx, from, m); });
    router.on<core::PlayerStylesMsg>(
        [this](SyncContext&, core::PlayerId, const core::PlayerStylesMsg& m) { on_styles(m); });
}

void StyleShare::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
}

void StyleShare::stop()
{
    m_book.clear();
    m_shown.clear();
    m_sent.reset();
    m_dirty = false;
    clear_player_colors();
    m_running = false;
}

core::StyleChoiceMsg StyleShare::own_choice()
{
    if (m_choice && m_choice_colour == m_config.colour && m_choice_body == m_config.character)
    {
        return *m_choice;
    }
    m_choice_colour = m_config.colour;
    m_choice_body = m_config.character;
    const auto colour = core::colour_from_name(m_config.colour);
    if (!colour && m_warned_colour != m_config.colour)
    {
        m_warned_colour = m_config.colour;
        log_warn(k_system,
                 std::format("[Player] Colour={} is not a colour GSSCoop knows; using Auto", m_config.colour));
    }
    const auto body = core::body_from_name(m_config.character);
    if (!body && m_warned_body != m_config.character)
    {
        m_warned_body = m_config.character;
        log_warn(k_system,
                 std::format("[Player] Character={} is not a character GSSCoop knows; using Auto", m_config.character));
    }
    m_choice = core::StyleChoiceMsg{colour.value_or(core::k_style_auto), body.value_or(core::k_style_auto)};
    return *m_choice;
}

void StyleShare::update(RC::Unreal::UWorld*, RC::Unreal::UObject*, double)
{
    if (!m_running)
    {
        return;
    }
    for (const auto& s : m_shown)
    {
        m_puppets.set_style(s.id, s.body, core::colour_rgb(s.colour));
    }
}

void StyleShare::tick(SyncContext& ctx)
{
    if (!m_running || !ctx.session.active())
    {
        return;
    }
    if (ctx.role == core::Role::Host)
    {
        host_tick(ctx);
        return;
    }
    const core::StyleChoiceMsg own = own_choice();
    if (!m_sent || !same_choice(*m_sent, own))
    {
        m_sent = own;
        ctx.out.to_host(own);
        log_info(k_system,
                 std::format("this player chose {}, {}", core::colour_name(own.colour), core::body_name(own.body)));
    }
}

void StyleShare::host_tick(SyncContext& ctx)
{
    const core::StyleChoiceMsg own = own_choice();
    if (!m_sent || !same_choice(*m_sent, own))
    {
        m_sent = own;
        m_book.choose(ctx.session.local_id(), own.colour, own.body);
        m_dirty = true;
    }
    if (!std::exchange(m_dirty, false))
    {
        return;
    }
    std::vector<core::PlayerStyle> styles = m_book.settle();
    if (styles == m_shown)
    {
        return;
    }
    ctx.out.broadcast(core::PlayerStylesMsg{styles});
    show(std::move(styles));
}

void StyleShare::on_join(SyncContext&, core::PlayerId id)
{
    if (!m_book.has(id))
    {
        m_book.choose(id, core::k_style_auto, core::k_style_auto);
    }
    m_dirty = true;
}

void StyleShare::on_left(SyncContext& ctx, core::PlayerId id)
{
    if (ctx.role == core::Role::Host)
    {
        m_book.remove(id);
        m_dirty = true;
    }
}

void StyleShare::on_choice(SyncContext& ctx, core::PlayerId from, const core::StyleChoiceMsg& msg)
{
    if (!m_running || ctx.role != core::Role::Host || !ctx.session.has_player(from))
    {
        return;
    }
    log_info(k_system,
             std::format("player {} chose {}, {}", from, core::colour_name(msg.colour), core::body_name(msg.body)));
    m_book.choose(from, msg.colour, msg.body);
    m_dirty = true;
}

void StyleShare::on_styles(const core::PlayerStylesMsg& msg)
{
    if (m_running && m_role == core::Role::Client)
    {
        show(msg.players);
    }
}

void StyleShare::show(std::vector<core::PlayerStyle> styles)
{
    log_info(k_system, "colours and characters: " + describe(styles));
    m_shown = std::move(styles);
    clear_player_colors();
    for (const auto& s : m_shown)
    {
        set_player_color(s.id, core::colour_rgb(s.colour));
    }
}

std::string StyleShare::dump() const
{
    return "styles: " + describe(m_shown);
}

} // namespace gsscoop::game
