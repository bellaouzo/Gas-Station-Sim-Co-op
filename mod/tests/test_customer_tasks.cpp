#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/sync/CustomerTasks.h"

#include <cstddef>
#include <variant>
#include <vector>

using namespace gsscoop::core;

TEST(customers_task_message_round_trips_and_rejects_bad_ones)
{
    const CustomerTaskMsg task{51, "GoToCash_C", 7, k_host_player, 1, 13.5f};
    const auto decoded = decode(encode(task));
    CHECK(decoded.has_value());
    const auto* t = decoded ? std::get_if<CustomerTaskMsg>(&*decoded) : nullptr;
    CHECK(t != nullptr);
    if (t)
    {
        CHECK(t->id == 51 && t->task == "GoToCash_C" && t->target == 7);
        CHECK(t->assistant == k_host_player && t->result == 1 && t->fuel == 13.5f);
    }
    CHECK(!decode(encode(CustomerTaskMsg{0, "GoToCash_C", 7, 0, 0})).has_value());
    CHECK(!decode(encode(CustomerTaskMsg{51, "", 7, 0, 0})).has_value());
    CHECK(!decode(encode(CustomerTaskMsg{51, "GoToCash_C", 7, 0, 3})).has_value());
    CHECK(!decode(encode(CustomerTaskMsg{51, "TakeFuel_C", 7, 0, 0, -1.f})).has_value());
}

TEST(customers_task_stages_follow_the_task_class)
{
    CHECK(stage_of("GoToCash_C") == CustomerStage::Paying);
    CHECK(stage_of("TakeFuel_C") == CustomerStage::Fueling);
    CHECK(stage_of("GoToHome_C") == CustomerStage::Travelling);
    CHECK(stage_of("TakeSoftDrink_C") == CustomerStage::Shopping);
    CHECK(stage_of("DLC_Airstrip_TakeHat_R2_C") == CustomerStage::Shopping);
    CHECK(stage_of("GoRelaxCustomer_C") == CustomerStage::Waiting);
    CHECK(stage_of("TakeToilet_C") == CustomerStage::Other);
    CHECK(stage_of("None") == CustomerStage::Other);
}

TEST(customers_tasks_report_changes_once_and_order_each_station)
{
    CustomerTasks tasks;
    CHECK(tasks.observe({51, "TakeFood_C", 3, 0, 2}));
    CHECK(!tasks.observe({51, "TakeFood_C", 3, 0, 2})); // unchanged
    CHECK(tasks.observe({52, "GoToCash_C", 7, 0, 2}));
    CHECK(tasks.observe({51, "GoToCash_C", 7, 0, 2})); // queues behind 52
    CHECK(tasks.observe({53, "GoToCash_C", 7, 0, 2}));
    const std::vector<NetId> queue{52, 51, 53};
    CHECK(tasks.at(7) == queue);

    CHECK(tasks.observe({52, "GoToCash_C", 7, k_host_player, 2})); // served; keeps its place
    CHECK(tasks.at(7) == queue);
    CHECK(tasks.find(52) && tasks.find(52)->assistant == k_host_player);

    tasks.forget(52);
    const std::vector<NetId> rest{51, 53};
    CHECK(tasks.at(7) == rest);
    CHECK(tasks.at(0).empty());
    CHECK_EQ(tasks.snapshot().size(), std::size_t{2});
    CHECK_EQ(tasks.count(CustomerStage::Paying), std::size_t{2});
    CHECK(tasks.observe({60, "TakeFuel_C", 9, 0, 2}));
    CHECK_EQ(tasks.count(CustomerStage::Fueling), std::size_t{1});
    CHECK_EQ(tasks.count(CustomerStage::Shopping), std::size_t{0});
    CHECK(tasks.observe({61, "GoToCarWash_C", 0, 0, 2}));
    CHECK(tasks.observe({62, "GoToCarRepair_C", 0, 0, 2}));
    CHECK_EQ(tasks.count(CustomerStage::Service), std::size_t{2});
    CHECK_EQ(tasks.count_task("GoToCarWash_C"), std::size_t{1});
    CHECK_EQ(tasks.count_task("GoToCash_C"), std::size_t{2});
    const std::vector<NetId> repair{62};
    CHECK(tasks.with_task("GoToCarRepair_C") == repair);
    CHECK(tasks.observe({63, "GoToCarRepair_C", 0, 0, 2}));
    const std::vector<NetId> two{62, 63};
    CHECK(tasks.with_task("GoToCarRepair_C") == two);
    CHECK(tasks.observe({62, "GoToHome_C", 0, 0, 0})); // repaired and leaving
    const std::vector<NetId> one{63};
    CHECK(tasks.with_task("GoToCarRepair_C") == one);

    // the HUD lines count only customers that reached their station
    CHECK_EQ(tasks.count_arrived(CustomerStage::Paying), std::size_t{0});
    CHECK(tasks.observe({51, "GoToCash_C", 7, 0, 2, 0.f, true}));
    CHECK(!tasks.observe({51, "GoToCash_C", 7, 0, 2, 0.f, true}));
    CHECK_EQ(tasks.count_arrived(CustomerStage::Paying), std::size_t{1});
    CHECK_EQ(tasks.count(CustomerStage::Paying), std::size_t{2});
    CHECK(tasks.observe({60, "TakeFuel_C", 9, 0, 2, 0.f, true}));
    CHECK_EQ(tasks.count_arrived(CustomerStage::Fueling), std::size_t{1});
    CHECK(tasks.observe({60, "GoToHome_C", 0, 0, 0}));
    CHECK_EQ(tasks.count_arrived(CustomerStage::Fueling), std::size_t{0});
    CHECK(tasks.with_task("Nothing_C").empty());
}

TEST(customers_tasks_revision_moves_only_with_a_change)
{
    CustomerTasks tasks;
    const auto start = tasks.revision();
    tasks.clear();
    tasks.forget(51);
    CHECK_EQ(tasks.revision(), start);
    tasks.observe({51, "TakeFood_C", 3, 0, 2});
    const auto added = tasks.revision();
    CHECK(added != start);
    tasks.observe({51, "TakeFood_C", 3, 0, 2});
    CHECK_EQ(tasks.revision(), added);
    tasks.observe({51, "GoToCash_C", 7, 0, 2});
    const auto changed = tasks.revision();
    CHECK(changed != added);
    tasks.forget(51);
    const auto forgotten = tasks.revision();
    CHECK(forgotten != changed);
    tasks.observe({52, "GoToCash_C", 7, 0, 2});
    const auto again = tasks.revision();
    tasks.clear();
    CHECK(tasks.revision() != again);
}
