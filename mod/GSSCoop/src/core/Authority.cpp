#include "Authority.h"

namespace gsscoop::core
{

SuppressMode suppress_mode_from_int(int value)
{
    switch (value)
    {
    case 1:
        return SuppressMode::Client;
    case 2:
        return SuppressMode::Always;
    default:
        return SuppressMode::Off;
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
