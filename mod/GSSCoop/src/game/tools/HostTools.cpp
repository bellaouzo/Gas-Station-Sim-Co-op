#include "HostTools.h"

#include "game/engine/Log.h"

#include <chrono>
#include <ctime>
#include <format>
#include <type_traits>
#include <variant>

namespace gsscoop::game
{
namespace
{

constexpr double k_publish_interval = 1.0;

std::string clock_now()
{
    const std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm local{};
    localtime_s(&local, &now);
    return std::format("{:02}:{:02}", local.tm_hour, local.tm_min);
}

} // namespace

HostTools::HostTools(HostToolsBridge& bridge, BuildingShare& building, std::string test_save)
    : m_bridge(bridge), m_building(building), m_saves(std::move(test_save))
{
    log_info("tools", "Host tools are on ([Debug] HostTools or GSSCOOP_HOST_TOOLS=1)");
}

void HostTools::on_load_map()
{
    for (ToolSet* set : m_sets)
    {
        set->forget();
    }
    m_singletons.clear();
    m_next_publish = 0;
}

void HostTools::note(const std::string& text)
{
    m_log.add(clock_now(), text);
    m_next_publish = 0;
}

ToolContext HostTools::context(const Frame& frame)
{
    ToolContext ctx;
    ctx.now = frame.now;
    if (frame.in_world)
    {
        ctx.controller = frame.controller;
        ctx.pawn = frame.pawn;
        ctx.world = frame.world;
        ctx.game_state = m_singletons.find(L"GSSGameState", frame.now);
        ctx.players = frame.players;
        ctx.puppets = frame.puppets;
    }
    return ctx;
}

void HostTools::tick(const Frame& frame)
{
    auto commands = m_bridge.take_commands();
    if (frame.client)
    {
        if (!std::exchange(m_was_client, true))
        {
            HostToolsView view;
            view.access = HostToolsView::Access::Client;
            m_bridge.publish(std::move(view));
        }
        return;
    }
    m_was_client = false;
    const ToolContext ctx = context(frame);
    const bool in_world = frame.in_world && ctx.game_state;
    if (in_world)
    {
        m_events.tick(ctx);
        for (auto& later : m_building.later(ctx))
        {
            record(later, "building");
        }
        for (auto& later : m_garage.later(ctx))
        {
            record(later, "garage:customer");
        }
    }
    for (const auto& command : commands)
    {
        std::visit(
            [&](const auto& c) {
                using T = std::decay_t<decltype(c)>;
                if constexpr (std::is_same_v<T, tools_cmd::Run>)
                {
                    run(ctx, c, in_world);
                }
                else
                {
                    undo(ctx, c.entry);
                }
            },
            command);
        m_next_publish = 0;
    }
    // Building the rows reads a lot of the world (every piece of litter, every shelf), so only for the tab.
    if (frame.now >= m_next_publish && m_bridge.watched())
    {
        m_next_publish = frame.now + k_publish_interval;
        publish(ctx, frame);
    }
}

void HostTools::run(const ToolContext& ctx, const tools_cmd::Run& command, bool in_world)
{
    for (ToolSet* set : m_sets)
    {
        if (!in_world && set != &m_saves)
        {
            continue;
        }
        auto result = set->run(ctx, command.id, command.amount);
        if (!result)
        {
            continue;
        }
        record(*result, command.id);
        return;
    }
    log_warn("tools", std::format("{} isn't available {}", command.id, in_world ? "here" : "without a loaded save"));
}

void HostTools::record(ToolResult& result, const std::string& id)
{
    if (result.ok)
    {
        log_info("tools", result.text);
        m_log.add(clock_now(), result.text, std::move(result.undo));
    }
    else
    {
        log_warn("tools", std::format("{} failed: {}", id, result.text));
        m_log.add(clock_now(), "Could not do that: " + result.text);
    }
}

void HostTools::undo(const ToolContext& ctx, std::uint32_t entry)
{
    const auto step = m_log.take_undo(entry);
    if (!step)
    {
        return;
    }
    const bool ok = step->kind == core::UndoStep::Kind::Stock ? m_products.remove(step->stock, ctx.now)
                                                              : m_economy.undo(*step, ctx.now);
    const std::string text = ok ? "Undid the change" : "Could not undo the change";
    log_info("tools", text);
    m_log.add(clock_now(), text);
}

void HostTools::publish(const ToolContext& ctx, const Frame& frame)
{
    HostToolsView view;
    const bool in_world = frame.in_world && ctx.game_state;
    view.access = in_world ? HostToolsView::Access::Host : HostToolsView::Access::Menu;
    for (ToolSet* set : m_sets)
    {
        if (in_world || set == &m_saves)
        {
            set->rows(ctx, view.rows);
        }
    }
    view.log = m_log.entries();
    view.morning = in_world ? m_world.morning_text(ctx) : std::string();
    view.test_save = m_saves.test_save_id();
    m_bridge.publish(std::move(view));
}

} // namespace gsscoop::game
