#include "WorldJoin.h"

#include "ClientSaves.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/ui/MainMenuButtons.h"
#include "NetStack.h"
#include "game/ui/SessionUi.h"

#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

#include <format>
#include <type_traits>
#include <utility>
#include <variant>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr double k_answer_grace = 10.0;     // added to the connect timeout: the host reads its save first
constexpr double k_stall_timeout = 20.0;    // no new bytes for this long
constexpr double k_menu_timeout = 60.0;     // leaving the world for the main menu
constexpr double k_continue_timeout = 20.0; // the menu enables Continue about 2 s after it opens
constexpr double k_continue_retry = 10.0;   // Continue ran but the menu is still up
constexpr const wchar_t* k_menu_map = STR("/Game/Maps/MenuMap/MainMenu4/Menu_Map4");

bool is_menu(std::string_view map)
{
    return map.starts_with("Menu");
}

} // namespace

bool open_main_menu(UObject* context)
{
    auto* statics = UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr,
                                                               STR("/Script/Engine.Default__GameplayStatics"));
    if (!statics || !context)
    {
        return false;
    }
    FunctionCall open(statics, STR("OpenLevel"));
    open.set("WorldContextObject", context);
    open.set("LevelName", FName(k_menu_map, FNAME_Add));
    open.set("bAbsolute", true);
    return open.invoke();
}

void WorldJoin::begin(Host host, core::SessionConfig config, std::string_view map, double now)
{
    if (busy())
    {
        return;
    }
    std::string error;
    m_transport = m_net.start_client(host.steam_id, host.address, error);
    if (!m_transport)
    {
        log_error("world", "could not start: " + error);
        m_ui.toast("Could not join: " + error, now, core::ToastKind::Error);
        return;
    }
    config.role = core::Role::Client;
    config.fetch_world = true;
    m_session = std::make_unique<core::Session>(*m_transport, std::move(config));
    m_session->set_map(std::string(map));
    m_host = std::move(host);
    m_stage = Stage::Fetching;
    m_deadline = now + m_net.connect_timeout_seconds() + k_answer_grace;
    m_received = 0;
    m_menu_requested = m_written = m_load_started = false;
    log_info("world", "asking the host for its save");
    m_ui.toast("Downloading the host's world...", now);
}

void WorldJoin::tick(double now, std::string_view map, bool in_world, UObject* context)
{
    switch (m_stage)
    {
    case Stage::Fetching:
        tick_fetch(now, is_menu(map));
        break;
    case Stage::ToMenu:
        if (is_menu(map))
        {
            m_stage = Stage::Continue;
            m_deadline = now + k_continue_timeout;
        }
        else
        {
            tick_to_menu(now, context);
        }
        break;
    case Stage::Continue:
        tick_continue(now);
        break;
    case Stage::Loading:
        if (in_world)
        {
            log_info("world", "the host's world is loaded; joining");
            m_stage = Stage::Ready;
        }
        else if (!m_load_started && is_menu(map) && now - m_continue_at > k_continue_retry)
        {
            m_stage = Stage::Continue;
            m_deadline = now + k_continue_timeout;
        }
        break;
    case Stage::Idle:
    case Stage::Ready:
        break;
    }
}

void WorldJoin::tick_fetch(double now, bool on_menu)
{
    for (const auto& event : m_transport->poll())
    {
        m_session->handle(event);
    }
    for (auto& event : m_session->take_events())
    {
        if (auto* got = std::get_if<core::ev::WorldReceived>(&event))
        {
            log_info("world", std::format("got the host's save {} ({} bytes)", got->file, got->data.size()));
            m_data = std::move(got->data);
            m_file = std::move(got->file);
            close_fetch();
            m_stage = on_menu ? Stage::Continue : Stage::ToMenu;
            m_deadline = now + (on_menu ? k_continue_timeout : k_menu_timeout);
            return;
        }
        if (const auto* rejected = std::get_if<core::ev::Rejected>(&event))
        {
            fail(std::format("{} ({})", core::reject_reason_text(rejected->reason), rejected->message), now);
            return;
        }
        if (const auto* ended = std::get_if<core::ev::Ended>(&event))
        {
            fail(ended->reached_host ? ended->reason : std::string("could not reach the host"), now);
            return;
        }
    }
    if (m_session->world_received() != m_received)
    {
        m_received = m_session->world_received();
        m_deadline = now + k_stall_timeout;
    }
    if (now > m_deadline)
    {
        fail(m_session->world_size() ? "the download stalled" : "no answer from the host", now);
    }
}

void WorldJoin::tick_to_menu(double now, UObject* context)
{
    if (!m_menu_requested)
    {
        m_menu_requested = true;
        log_info("world", "going to the main menu to load the host's world");
        if (!open_main_menu(context))
        {
            fail("could not open the main menu", now);
        }
        return;
    }
    if (now > m_deadline)
    {
        fail("the main menu never opened", now);
    }
}

void WorldJoin::tick_continue(double now)
{
    if (!m_written)
    {
        if (!m_saves.write_host_world(m_data, m_file))
        {
            fail("could not write the host's save (see the log)", now);
            return;
        }
        m_written = true;
        m_data = core::Bytes();
    }
    if (m_menu.continue_latest_save())
    {
        log_info("world", "loading the host's world");
        m_stage = Stage::Loading;
        m_continue_at = now;
        return;
    }
    if (now > m_deadline)
    {
        fail("the menu's Continue never became available", now);
    }
}

bool WorldJoin::cancel(std::string_view reason)
{
    if (!busy())
    {
        return false;
    }
    const bool loaded = m_load_started;
    log_info("world", std::format("stopped loading the host's world ({})", reason));
    reset();
    return loaded;
}

void WorldJoin::on_load_map(std::string_view map)
{
    if (!m_written || (m_stage != Stage::Continue && m_stage != Stage::Loading))
    {
        return;
    }
    if (is_menu(map))
    {
        if (m_load_started)
        {
            // The player left the host's world before the join finished. The saves go back with this load.
            log_info("world", "went back to the main menu while the host's world was loading; join stopped");
            reset();
        }
        return;
    }
    if (m_stage == Stage::Continue)
    {
        log_info("world", "the game started loading a save before the mod pressed Continue; it holds the host's "
                          "world, so the join goes on");
    }
    m_stage = Stage::Loading;
    m_load_started = true;
}

void WorldJoin::fail(std::string_view why, double now)
{
    log_error("world", std::format("could not load the host's world: {}", why));
    m_ui.toast(std::format("Could not join: {}", why), now, core::ToastKind::Error);
    reset();
}

void WorldJoin::reset()
{
    // Once the load has started the saves stay guarded; the next map load or leaving puts them back.
    if (m_written && !m_load_started)
    {
        m_saves.cancel_host_world();
    }
    close_fetch();
    m_net.stop();  // and the host's lobby, since this join is over
    m_stage = Stage::Idle;
    m_data = core::Bytes();
}

void WorldJoin::close_fetch()
{
    if (m_session)
    {
        m_session.reset();
        m_transport = nullptr;
        m_net.stop_transports();  // the lobby stays for the join that follows
    }
}

WorldJoin::Progress WorldJoin::progress() const
{
    using core::UiState;
    switch (m_stage)
    {
    case Stage::Fetching:
        if (m_session && m_session->world_size())
        {
            const std::uint32_t received = m_session->world_received();
            const std::uint32_t total = m_session->world_size();
            const auto fraction = static_cast<double>(received) / total;
            return {UiState::JoinStage::Downloading, static_cast<float>(fraction), received, total};
        }
        return {m_session && m_session->connected() ? UiState::JoinStage::AskingWorld
                                                    : UiState::JoinStage::Connecting};
    case Stage::ToMenu:
    case Stage::Continue:
    case Stage::Loading:
        return {UiState::JoinStage::Loading};
    default:
        return {};
    }
}

std::optional<WorldJoin::Host> WorldJoin::take_ready()
{
    if (m_stage != Stage::Ready)
    {
        return std::nullopt;
    }
    m_stage = Stage::Idle;
    return std::move(m_host);
}

} // namespace gsscoop::game
