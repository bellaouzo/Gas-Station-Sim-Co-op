#include "Check.h"
#include "core/UiState.h"

#include <string>
#include <vector>

using namespace gsscoop::core;

namespace
{

using Mode = UiState::Mode;
using Kind = UiState::TransportKind;
using Stage = UiState::JoinStage;
using Status = UiState::Status;
using Texts = std::vector<std::string>;

Status hosting(Kind kind, int players, std::string room = {})
{
    Status s{Mode::Hosting, kind, players};
    s.room_code = std::move(room);
    return s;
}

Status joining(std::string target, Stage stage, std::optional<float> progress = std::nullopt)
{
    Status s{Mode::Joining, Kind::Steam, 0, std::move(target), stage, progress};
    return s;
}

} // namespace

TEST(uistate_status_lines)
{
    UiState ui;
    CHECK_EQ(ui.status_line(), std::string("Co-op: off"));
    ui.set_status(hosting(Kind::Steam, 2));
    CHECK_EQ(ui.status_line(), std::string("Co-op: hosting, 2 players (Steam)"));
    ui.set_status(hosting(Kind::Enet, 1));
    CHECK_EQ(ui.status_line(), std::string("Co-op: hosting, 1 player (ENet)"));
    ui.set_status(hosting(Kind::Steam, 1, "K7P2QX"));
    CHECK_EQ(ui.status_line(), std::string("Co-op: hosting, 1 player (Steam), room code K7P2QX"));
    ui.set_status(joining("192.168.1.5", Stage::Connecting));
    CHECK_EQ(ui.status_line(), std::string("Co-op: joining 192.168.1.5"));
    ui.set_status(joining("via Steam", Stage::Downloading, 0.425f));
    CHECK_EQ(ui.status_line(), std::string("Co-op: joining via Steam, downloading the host's world 42%"));
    ui.set_status(Status{Mode::Connected, Kind::Enet, 3});
    CHECK_EQ(ui.status_line(), std::string("Co-op: connected, 3 players (ENet)"));
    Status ended{Mode::Ended};
    ended.reason = "kicked by host";
    ui.set_status(ended);
    CHECK_EQ(ui.status_line(), std::string("Co-op: ended, kicked by host"));
    ui.set_status(Status{Mode::Ended});
    CHECK_EQ(ui.status_line(), std::string("Co-op: ended"));
    CHECK_EQ(ui.mode(), Mode::Ended);
}

TEST(uistate_status_view_splits_the_bar)
{
    UiState ui;
    CHECK(ui.status_view().primary.empty());
    ui.set_status(hosting(Kind::Enet, 4, "K7P2QX"));
    auto v = ui.status_view();
    CHECK_EQ(v.primary, std::string("Hosting"));
    CHECK_EQ(v.secondary, std::string("4 players"));
    CHECK_EQ(v.tertiary, std::string("Direct"));
    CHECK_EQ(v.room_code, std::string("K7P2QX"));
    CHECK(!v.busy && !v.progress);

    ui.set_status(joining("via Steam", Stage::AskingWorld));
    v = ui.status_view();
    CHECK_EQ(v.tertiary, std::string("Asking for the world"));
    CHECK(v.busy && !v.progress);

    ui.set_status(joining("via Steam", Stage::Downloading, 0.5f));
    v = ui.status_view();
    CHECK(!v.busy && v.progress && *v.progress == 0.5f);

    ui.set_status(Status{Mode::Ended});
    v = ui.status_view();
    CHECK_EQ(v.primary, std::string("Session ended"));
    CHECK_EQ(v.secondary, std::string("Could not reach the host"));
    CHECK(v.tertiary.empty());
}

TEST(uistate_toasts_expire_after_their_lifetime)
{
    UiState ui;
    ui.toast("Alice joined", 10.0, ToastKind::Join);
    CHECK_EQ(ui.toast_texts(10.0), Texts{"Alice joined"});
    CHECK_EQ(ui.toast_texts(14.9), Texts{"Alice joined"});
    CHECK(ui.toast_texts(15.0).empty());
    ui.toast("Could not join", 20.0, ToastKind::Error);
    CHECK_EQ(ui.toast_texts(27.9), Texts{"Could not join"});
    const auto views = ui.visible_toasts(21.0);
    CHECK(views.size() == 1 && views[0].kind == ToastKind::Error);
    CHECK_NEAR(views[0].age, 1.0, 1e-9);
    CHECK_NEAR(views[0].lifetime, 8.0, 1e-9);
    CHECK_NEAR(views[0].fade_out, UiState::k_fade_out, 1e-9);
}

TEST(uistate_overflowing_toasts_fade_out_quickly)
{
    UiState ui;
    for (int i = 0; i < 6; ++i)
    {
        ui.toast("t" + std::to_string(i), 1.0 + i * 0.1);
    }
    // t0 and t1 were pushed out, each fading for 0.15 s from when it was pushed out
    CHECK_EQ(ui.toast_texts(1.5), (Texts{"t0", "t1", "t2", "t3", "t4", "t5"}));
    CHECK_EQ(ui.toast_texts(1.56), (Texts{"t1", "t2", "t3", "t4", "t5"}));
    const auto views = ui.visible_toasts(1.5);
    CHECK_NEAR(views[1].lifetime - views[1].age, 0.15, 1e-9);
    CHECK_NEAR(views[1].fade_out, UiState::k_cut_fade, 1e-9);
    CHECK_EQ(ui.toast_texts(2.0), (Texts{"t2", "t3", "t4", "t5"}));
}

TEST(uistate_repeated_toast_refreshes_instead_of_stacking)
{
    UiState ui;
    ui.toast("Bob left", 0.0);
    ui.toast("Alice joined", 1.0);
    ui.toast("Bob left", 4.0);
    CHECK_EQ(ui.toast_texts(4.0), (Texts{"Alice joined", "Bob left"}));
    CHECK_EQ(ui.toast_texts(7.0), Texts{"Bob left"}); // the refresh restarted its 5 s
    ui.toast("Alice joined", 20.0);                   // the old one expired long ago, so this is fresh
    CHECK_EQ(ui.toast_texts(20.0), Texts{"Alice joined"});
}

TEST(uistate_players_are_kept_as_given)
{
    UiState ui;
    CHECK(ui.players().empty());
    ui.set_players({PlayerView{1, "Host", std::nullopt, true}, PlayerView{2, "Alice", 40, false}});
    CHECK_EQ(ui.players().size(), std::size_t{2});
    CHECK(ui.players().size() == 2 && ui.players()[1].name == "Alice" && ui.players()[1].ping_ms == 40);
}

TEST(uistate_menu_line_follows_the_join)
{
    UiState ui;
    CHECK(ui.menu_line(0.0).text.empty());
    ui.set_status(joining("room K7P2QX", Stage::FindingRoom));
    auto line = ui.menu_line(0.0);
    CHECK_EQ(line.text, std::string("Looking for room K7P2QX..."));
    CHECK(line.busy && !line.can_cancel);

    ui.set_status(joining("via Steam", Stage::Connecting));
    line = ui.menu_line(0.0);
    CHECK_EQ(line.text, std::string("Connecting to the host..."));
    CHECK(line.busy && line.can_cancel);

    Status down = joining("via Steam", Stage::Downloading, 0.5f);
    down.received = 3 * 1024 * 1024 / 2;
    down.total = 3 * 1024 * 1024;
    ui.set_status(down);
    CHECK_EQ(ui.menu_line(0.0).text, std::string("Downloading the host's world: 50% (1.5 of 3.0 MB)"));
    down.received = 100;
    down.total = 400 * 1024;
    down.progress = 0.0f;
    ui.set_status(down);
    CHECK_EQ(ui.menu_line(0.0).text, std::string("Downloading the host's world: 0% (1 of 400 KB)"));

    ui.set_status(joining("via Steam", Stage::Loading));
    line = ui.menu_line(0.0);
    CHECK_EQ(line.text, std::string("Loading the host's world..."));
    CHECK(line.busy && !line.can_cancel);
}

TEST(uistate_join_shows_the_intros)
{
    UiState ui;
    Status wait = joining("Sam", Stage::HostIntro);
    wait.wait_seconds = 40;
    ui.set_status(wait);
    auto line = ui.menu_line(0.0);
    CHECK_EQ(line.text, std::string("The host is watching the intro. Their world follows in about 40 s..."));
    CHECK(line.busy && line.can_cancel);
    CHECK_EQ(ui.status_line(), std::string("Co-op: joining Sam, the host is watching the intro"));
    CHECK_EQ(ui.status_view().tertiary, std::string("Host is watching the intro"));
    wait.wait_seconds = 0;
    ui.set_status(wait);
    CHECK_EQ(ui.menu_line(0.0).text,
             std::string("The host is watching the intro. Their world follows when it ends..."));

    ui.set_status(joining("Sam", Stage::OwnIntro));
    line = ui.menu_line(0.0);
    CHECK(line.busy && !line.can_cancel);
    CHECK_EQ(ui.status_line(), std::string("Co-op: joining Sam after your intro"));
}

TEST(uistate_menu_line_keeps_problems_longer_than_the_toast)
{
    UiState ui;
    ui.toast("Looking for room code K7P2QX...", 10.0);
    CHECK_EQ(ui.menu_line(11.0).text, std::string("Looking for room code K7P2QX..."));
    CHECK(ui.menu_line(15.0).text.empty());
    ui.toast("Could not join: no answer from the host", 20.0, ToastKind::Error);
    const auto line = ui.menu_line(35.0);
    CHECK_EQ(line.text, std::string("Could not join: no answer from the host"));
    CHECK(line.kind == ToastKind::Error && !line.busy);
    CHECK(ui.toast_texts(35.0).empty());
    CHECK(ui.menu_line(20.0 + UiState::k_menu_problem_seconds).text.empty());
    // a running join wins over an older message
    ui.set_status(joining("via Steam", Stage::AskingWorld));
    CHECK_EQ(ui.menu_line(21.0).text, std::string("Connected. Waiting for the host's world..."));
}

TEST(uistate_menu_line_says_why_the_session_ended)
{
    UiState ui;
    Status ended;
    ended.mode = Mode::Ended;
    ended.reason = "The host left the game";
    ui.set_status(ended);
    const auto line = ui.menu_line(0.0);
    CHECK_EQ(line.text, std::string("The host left the game"));
    CHECK(line.kind == gsscoop::core::ToastKind::Warning && !line.busy);
}
