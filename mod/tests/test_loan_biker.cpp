#include "Check.h"
#include "core/protocol/LoanMessages.h"
#include "core/sync/LoanBikerSync.h"

#include <limits>

using namespace gsscoop::core;

namespace
{

bool valid(LoanBikerStep step, float amount)
{
    return LoanBikerMsg{step, amount}.valid();
}

} // namespace

TEST(loan_biker_msg_checks_its_amount)
{
    CHECK(valid(LoanBikerStep::Started, 200.f));
    CHECK(!valid(LoanBikerStep::Started, 0.f));
    CHECK(valid(LoanBikerStep::Paid, 0.f));
    CHECK(!valid(LoanBikerStep::Paid, -1.f));
    CHECK(!valid(LoanBikerStep::Paid, k_max_credits * 2.f));
    CHECK(!valid(LoanBikerStep::Paid, std::numeric_limits<float>::quiet_NaN()));
    CHECK(!valid(static_cast<LoanBikerStep>(3), 10.f));
}

TEST(loan_biker_host_sends_a_scene_only_for_a_debt)
{
    BikerHost host;
    CHECK(!host.started(0.f));
    CHECK(!host.active());
    CHECK(!host.ran(500.f, 300.f)); // no scene, nothing to report
    const auto start = host.started(-450.f);
    CHECK(start && start->step == LoanBikerStep::Started);
    CHECK_NEAR(start->amount, 450.f, 0.001);
    CHECK(host.active());
}

TEST(loan_biker_host_reports_the_payment_once)
{
    BikerHost host;
    host.started(-450.f);
    CHECK(!host.ran(300.f, 300.f)); // a run that touched no money
    const auto paid = host.ran(300.f, 0.f);
    CHECK(paid && paid->step == LoanBikerStep::Paid);
    CHECK_NEAR(paid->amount, 300.f, 0.001);
    CHECK(!host.ran(200.f, 100.f));
    host.started(-200.f); // the next loan's biker
    CHECK(host.ran(200.f, 0.f).has_value());
}

TEST(loan_biker_scene_plays_the_first_biker_after_a_request)
{
    BikerScene scene;
    CHECK(scene.init(1.0) == BikerScene::Init::Extra); // this game's own, before the host's came
    CHECK(scene.request(450.f, 2.0));
    CHECK(scene.waiting());
    CHECK(!scene.request(450.f, 2.5)); // one at a time
    CHECK(scene.take_add());
    CHECK(!scene.take_add());
    CHECK(scene.init(3.0) == BikerScene::Init::Ours);
    CHECK(scene.playing());
    CHECK(scene.init(4.0) == BikerScene::Init::Extra); // a second one while it plays
    CHECK(!scene.request(450.f, 5.0));
}

TEST(loan_biker_scene_reads_the_debt_once)
{
    BikerScene scene;
    scene.request(450.f, 0.0);
    CHECK_EQ(scene.credits_read(true), 0.f); // not started yet
    scene.init(1.0);
    CHECK_EQ(scene.credits_read(false), 0.f); // an extra biker sees nothing owed and leaves
    CHECK_NEAR(scene.credits_read(true), -450.f, 0.001);
    CHECK_EQ(scene.credits_read(true), 0.f); // its payment and forgiveness see nothing owed
}

TEST(loan_biker_scene_shows_the_widget_after_the_delay)
{
    BikerScene scene;
    CHECK(!scene.pay_reached(0.0));
    scene.request(450.f, 0.0);
    scene.init(1.0);
    CHECK(scene.pay_reached(20.0));
    CHECK(!scene.pay_reached(20.1));
    CHECK(!scene.take_widget(20.5));
    CHECK(scene.take_widget(20.0 + k_biker_pay_delay));
    CHECK(!scene.take_widget(30.0));
    CHECK(!scene.playing());
    CHECK(scene.request(100.f, 40.0)); // the next loan's
}

TEST(loan_biker_scene_finishes_on_its_own)
{
    BikerScene scene;
    CHECK(!scene.finished());
    scene.request(450.f, 0.0);
    CHECK(!scene.finished()); // not started yet
    scene.init(1.0);
    CHECK(scene.finished()); // the DLC 7 island's scene ends without the payment this game skips
    CHECK(!scene.playing());
    CHECK(!scene.pay_reached(2.0));
    CHECK(scene.request(450.f, 3.0));
}

TEST(loan_biker_scene_shows_what_the_host_took)
{
    BikerScene scene;
    scene.request(450.f, 0.0);
    // Before the host paid: what its PayLoan will take from the shared wallet.
    CHECK_NEAR(scene.taken(300.f, -450.f), 300.f, 0.001);
    CHECK_NEAR(scene.taken(900.f, -450.f), 450.f, 0.001);
    CHECK_EQ(scene.taken(-20.f, -450.f), 0.f);
    CHECK_EQ(scene.taken(300.f, 0.f), 0.f);
    CHECK_EQ(scene.taken(std::nullopt, -450.f), 0.f);
    scene.paid(275.f);
    CHECK_NEAR(scene.taken(0.f, 0.f), 275.f, 0.001);
    scene.request(10.f, 1.0); // still waiting: keeps the host's figure
    CHECK_NEAR(scene.taken(0.f, 0.f), 275.f, 0.001);
}

TEST(loan_biker_scene_drops_stale_scenes)
{
    BikerScene scene;
    scene.request(450.f, 0.0);
    CHECK(!scene.expire(k_biker_start_wait));
    CHECK(scene.expire(k_biker_start_wait + 1.0));
    CHECK(scene.init(200.0) == BikerScene::Init::Extra);
    CHECK(scene.request(450.f, 300.0));
    scene.init(301.0);
    CHECK(!scene.expire(301.0 + k_biker_max_length));
    CHECK(scene.expire(302.0 + k_biker_max_length));
    CHECK(scene.request(450.f, 700.0));
}
