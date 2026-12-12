#include "WorldJoin.h"

#include "ClientSaves.h"
#include "core/protocol/SessionMessages.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/ui/MainMenuButtons.h"
#include "game/ui/SessionUi.h"
#include "IntroWatch.h"
#include "NetStack.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <type_traits>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <utility>
#include <variant>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr double k_answer_grace = 10.0;  // added to the connect timeout: the host reads its save first
constexpr double k_stall_timeout = 20.0; // no new bytes for this long
// The host repeats its wait notice every 5 s, so this much silence means it is gone.
constexpr double k_wait_timeout = 15.0;
// A host's intro takes about 66 s from its map load; a wait longer than this is not an intro.
constexpr double k_max_host_wait = 240.0;
constexpr double k_new_game_timeout = 60.0; // from starting the player's own new game to being in it
constexpr const wchar_t* k_menu_map = STR("/Game/Maps/MenuMap/MainMenu4/Menu_Map4");

bool is_menu(std::string_view map)
{
    return map.starts_with("Menu");
}

} // namespace

bool open_main_menu(UObject* context)
{
    auto* statics =
        UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr, STR("/Script/Engine.Default__GameplayStatics"));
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
    config.role = core::Role::Client;
    config.fetch_world = true;
    m_host = std::move(host);
    m_config = std::move(config);
    m_data = core::Bytes();
    m_menu_requested = m_written = m_load_started = m_load_called = m_opened = m_new_game_started = false;
    m_fell_back = false;
    if (m_intro.running())
    {
        log_info("world", "your new-game intro is playing; the host's world is fetched once it ends");
        m_ui.toast("Joining once your intro ends", now);
        m_stage = Stage::OwnIntro;
        return;
    }
    start_fetch(now, map);
}

void WorldJoin::start_fetch(double now, std::string_view map)
{
    std::string error;
    m_transport = m_net.start_client(m_host.steam_id, m_host.address, error);
    if (!m_transport)
    {
        fail("could not start: " + error, now);
        return;
    }
    m_session = std::make_unique<core::Session>(*m_transport, m_config);
    m_session->set_map(std::string(map));
    m_stage = Stage::Fetching;
    m_deadline = now + m_net.connect_timeout_seconds() + k_answer_grace;
    m_received = 0;
    m_wait.reset();
    log_info("world", "asking the host for its save");
    m_ui.toast("Downloading the host's world...", now);
}

void WorldJoin::tick(double now, std::string_view map, bool in_world, UObject* context)
{
    switch (m_stage)
    {
    case Stage::OwnIntro:
        tick_own_intro(now, map, in_world);
        break;
    case Stage::Fetching:
        tick_fetch(now, map);
        break;
    case Stage::DirectLoad:
        tick_direct(now, map, context);
        break;
    case Stage::ToMenu:
        tick_to_menu(now, map, context);
        break;
    case Stage::Continue:
        tick_continue(now);
        break;
    case Stage::Loading:
        tick_loading(now, map, in_world);
        break;
    case Stage::Idle:
    case Stage::Ready:
        break;
    }
}

void WorldJoin::tick_fetch(double now, std::string_view map)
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
            m_level = std::move(got->map);
            close_fetch();
            m_stage = Stage::DirectLoad;
            m_written = m_load_called = m_opened = false;
            return;
        }
        if (const auto* wait = std::get_if<core::ev::WorldWait>(&event))
        {
            on_wait(*wait, now, is_menu(map));
            if (m_stage != Stage::Fetching)
            {
                return;
            }
            continue;
        }
        if (const auto* rejected = std::get_if<core::ev::Rejected>(&event))
        {
            fail(std::format("{} ({})", core::reject_reason_text(rejected->reason), rejected->message), now);
            return;
        }
        if (const auto* ended = std::get_if<core::ev::Ended>(&event))
        {
            fail(ended->reason, now);
            return;
        }
    }
    if (m_session->world_received() != m_received)
    {
        m_received = m_session->world_received();
        m_deadline = now + k_stall_timeout;
    }
    if (m_wait && now - m_wait_since > k_max_host_wait)
    {
        fail("the host's intro never ended", now);
    }
    else if (now > m_deadline)
    {
        fail(m_session->world_size() ? "the download stalled"
             : m_wait                ? "the host stopped answering during its intro"
                                     : "no answer from the host",
             now);
    }
}

void WorldJoin::on_wait(const core::ev::WorldWait& wait, double now, bool on_menu)
{
    using core::WorldWaitReason;
    const bool intro = wait.reason == WorldWaitReason::Intro;
    if (!on_menu && !intro)
    {
        log_info("world", "the host's world is a new game that just started; its save follows");
        return;
    }
    if (on_menu && !m_new_game_started)
    {
        // Watch the intro too, then fetch the host's world afresh once it is over.
        const std::string level = wait.map.empty() ? std::string("DemoMapka") : wait.map;
        if (m_menu.start_new_game(level))
        {
            log_info("world", std::format("the host {}; starting a new game on {} so you see the intro too, and "
                                          "loading the host's world after it",
                                          intro ? "is watching the new-game intro" : "just started a new game", level));
            m_ui.toast("Starting a new game: you watch the intro too", now);
            close_fetch();
            m_new_game_started = true;
            m_stage = Stage::OwnIntro;
            m_deadline = now + k_new_game_timeout;
            return;
        }
        log_warn("world", "could not start a new game from the menu; waiting for the host's world here");
    }
    if (!intro)
    {
        return;
    }
    if (!m_wait)
    {
        m_wait_since = now;
        log_info("world",
                 std::format("the host is watching the new-game intro; its world follows in about {} s", wait.seconds));
    }
    m_wait = wait;
    m_wait_until = now + wait.seconds;
    m_deadline = now + k_wait_timeout;
}

void WorldJoin::tick_own_intro(double now, std::string_view map, bool in_world)
{
    if (m_intro.running())
    {
        return; // never cut an intro off
    }
    if (in_world)
    {
        log_info("world", "the intro is over; fetching the host's world");
        start_fetch(now, map);
        return;
    }
    if (!is_menu(map))
    {
        return; // a map is loading
    }
    if (!m_new_game_started || now > m_deadline)
    {
        if (m_new_game_started)
        {
            log_warn("world", "the new game never started; fetching the host's world from the menu");
        }
        start_fetch(now, map);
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
    m_net.stop(); // and the host's lobby, since this join is over
    m_stage = Stage::Idle;
    m_data = core::Bytes();
    m_wait.reset();
    m_written = m_new_game_started = false;
}

void WorldJoin::close_fetch()
{
    if (m_session)
    {
        m_session.reset();
        m_transport = nullptr;
        m_net.stop_transports(); // the lobby stays for the join that follows
    }
}

WorldJoin::Progress WorldJoin::progress(double now) const
{
    using core::UiState;
    switch (m_stage)
    {
    case Stage::OwnIntro:
        return {UiState::JoinStage::OwnIntro};
    case Stage::Fetching:
        if (m_session && m_session->world_size())
        {
            const std::uint32_t received = m_session->world_received();
            const std::uint32_t total = m_session->world_size();
            const auto fraction = static_cast<double>(received) / total;
            return {UiState::JoinStage::Downloading, static_cast<float>(fraction), received, total};
        }
        if (m_wait)
        {
            const int left = static_cast<int>(std::ceil(std::max(0.0, m_wait_until - now)));
            return {UiState::JoinStage::HostIntro, std::nullopt, 0, 0, left};
        }
        return {m_session && m_session->connected() ? UiState::JoinStage::AskingWorld : UiState::JoinStage::Connecting};
    case Stage::DirectLoad:
        return {m_intro.running() ? UiState::JoinStage::OwnIntro : UiState::JoinStage::Loading};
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
