#include "Authority.h"

namespace gsscoop::core
{

SuppressMode suppress_mode_from_int(int value)
{
    switch (value)
    {
    case 0:
        return SuppressMode::Off;
    case 2:
        return SuppressMode::Always;
    default:
        return SuppressMode::Client;
    }
}

bool suppression_active(SuppressMode mode, bool in_session, Role role)
{
    switch (mode)
    {
    case SuppressMode::Off:
        return false;
    case SuppressMode::Always:
        return true;
    case SuppressMode::Client:
        return in_session && role == Role::Client;
    }
    return false;
}

} // namespace gsscoop::core
