#pragma once
// One row of SyncSystems' list: a system, the setting that switches it on and how it has fared this session.
#include "core/Faults.h"
#include "core/TickProfile.h"
#include "platform/Config.h"
#include "SyncSystem.h"

#include <cstdint>
#include <string>

namespace gsscoop::game
{

struct SyncEntry
{
    using Gate = bool (*)(const platform::Config&);

    // A system that throws this many frames in a row is left out for the rest of the session.
    static constexpr std::uint32_t k_fault_limit = 300;

    SyncSystem* system;
    Gate on;               // started only while this is true
    bool always_installed; // hooks installed even while switched off
    core::TickProfile::Part part{};
    std::string name;
    core::FaultCounter update_faults{k_fault_limit};
    core::FaultCounter tick_faults{k_fault_limit};
    bool off{}; // no update or tick until the next session; its hooks and messages still run
};

} // namespace gsscoop::game
