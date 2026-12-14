#include "Check.h"
#include "core/Bytes.h"
#include "core/protocol/Protocol.h"
#include "core/sync/DecalDesignSync.h"

#include <string>
#include <variant>
#include <vector>

using namespace gsscoop::core;

namespace
{

const DecalDesign k_heart{"DecalRow0003", 1};
const DecalDesign k_frame{"DecalRow0030", 2};
const DecalDesign k_ghost{"DecalRow0400", 15};

} // namespace

TEST(decal_design_nothing_counts_before_the_first_read)
{
    DecalDesignSync sync;
    CHECK(!sync.based());
    CHECK(sync.bought_here({k_heart}).empty());
    sync.rebase({k_heart});
    CHECK(sync.based());
    CHECK(sync.bought_here({k_heart}).empty());
}

TEST(decal_design_a_purchase_shows_once)
{
    DecalDesignSync sync;
    sync.rebase({k_heart});
    const auto fresh = sync.bought_here({k_heart, k_frame});
    CHECK_EQ(fresh.size(), std::size_t{1});
    CHECK(fresh[0] == k_frame);
    CHECK(sync.bought_here({k_heart, k_frame}).empty());
}

TEST(decal_design_a_new_game_state_is_read_again)
{
    DecalDesignSync sync;
    sync.rebase({k_heart, k_frame});
    // a reload brings the save's list back; none of it was bought now
    sync.rebase({k_heart, k_frame, k_ghost});
    CHECK(sync.bought_here({k_heart, k_frame, k_ghost}).empty());
}

TEST(decal_design_host_session_list_counts_each_once)
{
    DecalDesignSync sync;
    CHECK(sync.add(k_frame));
    CHECK(!sync.add(k_frame));
    CHECK(!sync.add(DecalDesign{"DecalRow0030", 7}));
    CHECK(sync.add(k_ghost));
    CHECK_EQ(sync.session().size(), std::size_t{2});
    CHECK(sync.in_session("DecalRow0400"));
    CHECK(!sync.add(DecalDesign{"", 1}));
    CHECK(!sync.add(DecalDesign{"DecalRow0001", k_decal_unlock_types}));
}

TEST(decal_design_session_list_is_capped)
{
    DecalDesignSync sync;
    for (std::size_t i = 0; i < k_max_decal_designs; ++i)
    {
        CHECK(sync.add(DecalDesign{"DecalRow" + std::to_string(i), 1}));
    }
    CHECK(!sync.add(DecalDesign{"DecalRow9999", 1}));
    CHECK((DecalDesignsMsg{sync.session()}.valid()));
}

TEST(decal_design_missing_lists_what_this_game_lacks)
{
    DecalDesignSync sync;
    sync.rebase({k_heart});
    CHECK(sync.receive({k_frame, k_heart}));
    CHECK(!sync.receive({k_frame}));
    const auto todo = sync.missing({k_heart});
    CHECK_EQ(todo.size(), std::size_t{1});
    CHECK(todo[0] == k_frame);
    sync.applied(k_frame);
    // the design this sync added isn't the player's own purchase
    CHECK(sync.bought_here({k_heart, k_frame}).empty());
    CHECK(sync.missing({k_heart, k_frame}).empty());
}

TEST(decal_design_one_arriving_from_the_host_is_not_reported)
{
    DecalDesignSync sync;
    sync.rebase({});
    sync.receive({k_ghost});
    // the game shows it before this sync marked it added
    CHECK(sync.bought_here({k_ghost}).empty());
    CHECK(sync.missing({k_ghost}).empty());
}

TEST(decal_design_own_purchase_then_the_hosts_list)
{
    DecalDesignSync sync;
    sync.rebase({k_heart});
    CHECK_EQ(sync.bought_here({k_heart, k_frame}).size(), std::size_t{1});
    CHECK(sync.receive({k_frame}));
    CHECK(sync.missing({k_heart, k_frame}).empty());
    CHECK(sync.bought_here({k_heart, k_frame}).empty());
}

TEST(decal_design_a_bad_entry_in_the_game_is_skipped)
{
    DecalDesignSync sync;
    sync.rebase({});
    CHECK(sync.bought_here({DecalDesign{"None", 99}}).empty());
}

TEST(decal_design_reset_forgets_everything)
{
    DecalDesignSync sync;
    sync.rebase({k_heart});
    sync.add(k_frame);
    sync.reset();
    CHECK(!sync.based());
    CHECK(sync.session().empty());
    CHECK(sync.missing({}).empty());
}

TEST(decal_design_messages_check_their_fields)
{
    CHECK((DecalDesignBoughtMsg{k_heart}.valid()));
    CHECK(!(DecalDesignBoughtMsg{DecalDesign{"", 1}}.valid()));
    CHECK(!(DecalDesignBoughtMsg{DecalDesign{std::string(k_max_design_name + 1, 'a'), 1}}.valid()));
    CHECK(!(DecalDesignBoughtMsg{DecalDesign{"DecalRow0001", 31}}.valid()));
    CHECK((DecalDesignsMsg{}.valid()));
    CHECK((DecalDesignsMsg{{k_heart, k_ghost}}.valid()));
    CHECK(!(DecalDesignsMsg{{k_heart, DecalDesign{"", 0}}}.valid()));
}

TEST(decal_design_list_round_trips)
{
    const auto back = decode(encode(DecalDesignsMsg{{k_heart, k_frame, k_ghost}}));
    CHECK(back.has_value());
    const auto* msg = back ? std::get_if<DecalDesignsMsg>(&*back) : nullptr;
    CHECK(msg != nullptr);
    CHECK((msg && msg->designs == std::vector<DecalDesign>{k_heart, k_frame, k_ghost}));
}
