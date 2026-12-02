#include "Check.h"

#include "core/HookTable.h"

using gsscoop::core::HookState;
using gsscoop::core::HookTable;
using gsscoop::core::parse_hook_path;

TEST(hooktable_parse_native_and_blueprint_paths)
{
    const auto native = parse_hook_path("/Script/GSS2.GSSPlayerState:AddMoney");
    CHECK(native.has_value());
    CHECK_EQ(native->owner, std::string("/Script/GSS2.GSSPlayerState"));
    CHECK_EQ(native->function, std::string("AddMoney"));

    const auto bp = parse_hook_path("/Game/Blueprints/AICharacters/AIHumanBase_BP.AIHumanBase_BP_C:Task Result");
    CHECK(bp.has_value());
    CHECK_EQ(bp->owner, std::string("/Game/Blueprints/AICharacters/AIHumanBase_BP.AIHumanBase_BP_C"));
    CHECK_EQ(bp->function, std::string("Task Result"));
}

TEST(hooktable_parse_rejects_malformed_paths)
{
    CHECK(!parse_hook_path("").has_value());
    CHECK(!parse_hook_path("AddMoney").has_value());
    CHECK(!parse_hook_path("GSSPlayerState:AddMoney").has_value());
    CHECK(!parse_hook_path("/Script/GSS2.GSSPlayerState").has_value());
    CHECK(!parse_hook_path("/Script/GSS2.GSSPlayerState:").has_value());
    CHECK(!parse_hook_path("/Script/GSS2:AddMoney").has_value());
}

TEST(hooktable_new_hook_is_due_at_once_and_resolves)
{
    HookTable t(2.0);
    const auto id = t.add("/Script/GSS2.GSSPlayerState:AddMoney", "money");
    CHECK_EQ(t.state(id), HookState::Pending);
    CHECK_EQ(t.due(0.0).size(), std::size_t{1});
    t.resolved(id);
    CHECK_EQ(t.state(id), HookState::Active);
    CHECK(t.due(100.0).empty());
    CHECK_EQ(t.count(HookState::Active), std::size_t{1});
}

TEST(hooktable_missing_logs_once_and_retries_after_interval)
{
    HookTable t(2.0);
    const auto id = t.add("/Game/X.X_C:F", "test");
    CHECK(t.missing(id, 10.0));
    CHECK(t.due(11.0).empty());
    CHECK_EQ(t.due(12.0).size(), std::size_t{1});
    CHECK(!t.missing(id, 12.0));
    CHECK(!t.missing(id, 14.0));
    CHECK_EQ(t.state(id), HookState::Pending);
}

TEST(hooktable_unsupported_is_final_and_logs_once)
{
    HookTable t;
    const auto id = t.add("/Script/Engine.Actor:ReceiveBeginPlay", "test");
    CHECK(t.unsupported(id));
    CHECK(!t.unsupported(id));
    CHECK(t.due(1000.0).empty());
    CHECK_EQ(t.count(HookState::Unsupported), std::size_t{1});
}

TEST(hooktable_lost_hook_is_due_now_and_logs_again)
{
    HookTable t(2.0);
    const auto id = t.add("/Game/X.X_C:F", "test");
    CHECK(t.missing(id, 0.0));
    t.resolved(id);
    t.lost(id, 50.0);
    CHECK_EQ(t.state(id), HookState::Pending);
    CHECK_EQ(t.due(50.0).size(), std::size_t{1});
    CHECK(t.missing(id, 50.0));
}

TEST(hooktable_keeps_path_and_system)
{
    HookTable t;
    const auto a = t.add("/Script/GSS2.A:F", "money");
    const auto b = t.add("/Script/GSS2.B:G", "time");
    CHECK_EQ(t.size(), std::size_t{2});
    CHECK_EQ(t.path(b), std::string("/Script/GSS2.B:G"));
    CHECK_EQ(t.system(a), std::string("money"));
}
