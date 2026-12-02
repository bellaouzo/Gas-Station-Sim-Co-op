#include "Check.h"

#include "core/UiState.h"

#include <string>
#include <vector>

using namespace gsscoop::core;

namespace
{

using Mode = UiState::Mode;
using Kind = UiState::TransportKind;
using Texts = std::vector<std::string>;

} // namespace

TEST(uistate_status_lines)
{
    UiState ui;
    CHECK_EQ(ui.status_line(), std::string("Co-op: off"));
    ui.set_status(Mode::Hosting, Kind::Steam, 2, {});
    CHECK_EQ(ui.status_line(), std::string("Co-op: hosting, 2 players (Steam)"));
    ui.set_status(Mode::Hosting, Kind::Enet, 1, {});
    CHECK_EQ(ui.status_line(), std::string("Co-op: hosting, 1 player (ENet)"));
    ui.set_status(Mode::Hosting, Kind::Steam, 1, "room code K7P2QX");
    CHECK_EQ(ui.status_line(), std::string("Co-op: hosting, 1 player (Steam), room code K7P2QX"));
    ui.set_status(Mode::Joining, Kind::Enet, 0, "192.168.1.5");
    CHECK_EQ(ui.status_line(), std::string("Co-op: joining 192.168.1.5"));
    ui.set_status(Mode::Connected, Kind::Enet, 3, {});
    CHECK_EQ(ui.status_line(), std::string("Co-op: connected, 3 players (ENet)"));
    ui.set_status(Mode::Ended, Kind::Enet, 0, "kicked by host");
    CHECK_EQ(ui.status_line(), std::string("Co-op: ended, kicked by host"));
    ui.set_status(Mode::Ended, Kind::Enet, 0, {});
    CHECK_EQ(ui.status_line(), std::string("Co-op: ended"));
    CHECK_EQ(ui.mode(), Mode::Ended);
}

TEST(uistate_toasts_expire_after_their_lifetime)
{
    UiState ui;
    ui.toast("Alice joined", 10.0);
    CHECK_EQ(ui.visible_toasts(10.0), Texts{"Alice joined"});
    CHECK_EQ(ui.visible_toasts(14.9), Texts{"Alice joined"});
    CHECK(ui.visible_toasts(15.0).empty());
}

TEST(uistate_toasts_keep_the_newest_four)
{
    UiState ui;
    for (int i = 0; i < 6; ++i)
    {
        ui.toast("t" + std::to_string(i), 1.0 + i * 0.1);
    }
    CHECK_EQ(ui.visible_toasts(2.0), (Texts{"t2", "t3", "t4", "t5"}));
}

TEST(uistate_repeated_toast_refreshes_instead_of_stacking)
{
    UiState ui;
    ui.toast("Bob left", 0.0);
    ui.toast("Alice joined", 1.0);
    ui.toast("Bob left", 4.0);
    CHECK_EQ(ui.visible_toasts(4.0), (Texts{"Alice joined", "Bob left"}));
    CHECK_EQ(ui.visible_toasts(7.0), Texts{"Bob left"});  // the refresh restarted its 5 s
    ui.toast("Alice joined", 20.0);  // the old one expired long ago, so this is fresh
    CHECK_EQ(ui.visible_toasts(20.0), Texts{"Alice joined"});
}

TEST(uistate_players_are_kept_as_given)
{
    UiState ui;
    CHECK(ui.players().empty());
    ui.set_players({PlayerView{1, "Host", std::nullopt, true}, PlayerView{2, "Alice", 40, false}});
    CHECK_EQ(ui.players().size(), std::size_t{2});
    CHECK(ui.players().size() == 2 && ui.players()[1].name == "Alice" && ui.players()[1].ping_ms == 40);
}
