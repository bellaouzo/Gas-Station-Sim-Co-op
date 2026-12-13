#include "Check.h"
#include "core/Faults.h"
#include "core/ScopedSet.h"

#include <stdexcept>
#include <string>

using gsscoop::core::FaultCounter;
using gsscoop::core::ScopedSet;

TEST(faults_log_the_first_then_once_per_interval_with_a_count)
{
    FaultCounter faults;
    auto r = faults.failed(100.0);
    CHECK(r.log && r.repeats == 0 && !r.gave_up);
    for (int i = 0; i < 40; ++i)
    {
        CHECK(!faults.failed(100.0 + i * 0.5).log);
    }
    r = faults.failed(100.0 + FaultCounter::k_log_interval);
    CHECK(r.log);
    CHECK_EQ(r.repeats, 40u);
    CHECK(!faults.failed(131.0).log);
    r = faults.failed(161.0);
    CHECK(r.log);
    CHECK_EQ(r.repeats, 1u);
    CHECK_EQ(faults.total(), 44u);
}

TEST(faults_without_a_limit_never_give_up)
{
    FaultCounter faults;
    for (int i = 0; i < 10000; ++i)
    {
        CHECK(!faults.failed(i * 0.01).gave_up);
    }
    CHECK(!faults.gave_up());
}

TEST(faults_give_up_once_after_the_limit_in_a_row)
{
    FaultCounter faults(3);
    CHECK(!faults.failed(1.0).gave_up);
    CHECK(!faults.failed(1.1).gave_up);
    const auto r = faults.failed(1.2);
    CHECK(r.gave_up && r.log);
    CHECK_EQ(r.repeats, 1u);
    CHECK(faults.gave_up());
    CHECK(!faults.failed(1.3).gave_up);
    CHECK(faults.gave_up());
}

TEST(faults_a_pass_starts_the_row_over)
{
    FaultCounter faults(3);
    for (int i = 0; i < 50; ++i)
    {
        CHECK(!faults.failed(i).gave_up);
        CHECK(!faults.failed(i + 0.1).gave_up);
        faults.passed();
    }
    CHECK(!faults.gave_up());
    CHECK_EQ(faults.total(), 100u);
}

TEST(faults_reset_forgets_everything_but_the_limit)
{
    FaultCounter faults(2);
    faults.failed(1.0);
    CHECK(faults.failed(1.1).gave_up);
    faults.reset();
    CHECK(!faults.gave_up());
    CHECK_EQ(faults.total(), 0u);
    const auto r = faults.failed(1.2);
    CHECK(r.log && !r.gave_up);
    CHECK(faults.failed(1.3).gave_up);
}

TEST(faults_text_names_the_repeats)
{
    CHECK_EQ(gsscoop::core::fault_text("bad index", {true, 0, false}), std::string("bad index"));
    CHECK_EQ(gsscoop::core::fault_text("bad index", {true, 41, false}),
             std::string("bad index (and 41 more since the last line)"));
}

TEST(faults_current_error_reads_the_exception_being_handled)
{
    std::string text;
    try
    {
        throw std::runtime_error("no such shelf");
    }
    catch (...)
    {
        text = gsscoop::core::current_error();
    }
    CHECK_EQ(text, std::string("no such shelf"));
    try
    {
        throw 7;
    }
    catch (...)
    {
        text = gsscoop::core::current_error();
    }
    CHECK_EQ(text, std::string("unknown error"));
}

TEST(scoped_set_puts_the_old_value_back)
{
    bool flag = false;
    {
        ScopedSet set(flag, true);
        CHECK(flag);
    }
    CHECK(!flag);
    int depth = 4;
    {
        ScopedSet outer(depth, 5);
        {
            ScopedSet inner(depth, 6);
            CHECK_EQ(depth, 6);
        }
        CHECK_EQ(depth, 5);
    }
    CHECK_EQ(depth, 4);
}

TEST(scoped_set_puts_it_back_on_a_throw_and_an_early_return)
{
    bool flag = false;
    try
    {
        ScopedSet set(flag, true);
        throw std::runtime_error("failed");
    }
    catch (const std::exception&)
    {
    }
    CHECK(!flag);
    const auto early = [&flag](bool leave) {
        ScopedSet set(flag, true);
        if (leave)
        {
            return 1;
        }
        return 2;
    };
    CHECK_EQ(early(true), 1);
    CHECK(!flag);
}

TEST(scoped_set_restore_ends_it_early_and_only_once)
{
    const char* who = nullptr;
    const char* host = "host";
    ScopedSet set(who, host);
    CHECK(who == host);
    set.restore();
    CHECK(who == nullptr);
    who = host;
    set.restore();
    CHECK(who == host);
}
