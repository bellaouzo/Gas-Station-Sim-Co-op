#pragma once
#include "core/session/Session.h"

namespace gsscoop::core
{

enum class SuppressMode
{
    Off = 0,
    Client = 1,
    Always = 2,  // single instance testing, no session needed
};

SuppressMode suppress_mode_from_int(int value);

bool suppression_active(SuppressMode mode, bool in_session, Role role);

} // namespace gsscoop::core
