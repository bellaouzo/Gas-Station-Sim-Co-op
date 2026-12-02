#include "Check.h"

#include "core/Authority.h"

using gsscoop::core::Role;
using gsscoop::core::suppress_mode_from_int;
using gsscoop::core::suppression_active;
using gsscoop::core::SuppressMode;

TEST(authority_mode_from_int_defaults_to_client)
{
    CHECK_EQ(suppress_mode_from_int(0), SuppressMode::Off);
    CHECK_EQ(suppress_mode_from_int(1), SuppressMode::Client);
    CHECK_EQ(suppress_mode_from_int(2), SuppressMode::Always);
    CHECK_EQ(suppress_mode_from_int(-1), SuppressMode::Client);
    CHECK_EQ(suppress_mode_from_int(7), SuppressMode::Client);
}

TEST(authority_client_mode_only_for_a_client_in_a_session)
{
    CHECK(suppression_active(SuppressMode::Client, true, Role::Client));
    CHECK(!suppression_active(SuppressMode::Client, true, Role::Host));
    CHECK(!suppression_active(SuppressMode::Client, false, Role::Client));
    CHECK(!suppression_active(SuppressMode::Client, false, Role::Host));
}

TEST(authority_off_and_always_ignore_the_session)
{
    CHECK(!suppression_active(SuppressMode::Off, true, Role::Client));
    CHECK(suppression_active(SuppressMode::Always, false, Role::Host));
    CHECK(suppression_active(SuppressMode::Always, true, Role::Host));
}
