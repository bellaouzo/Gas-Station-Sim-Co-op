#pragma once
// Worker messages (docs/protocol.md, "Workers"); part of the Message variant in Protocol.h.
#include "Checks.h"
#include "core/Types.h"
#include "MsgType.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

namespace gsscoop::core
{

// The roster index when the host couldn't read it.
inline constexpr std::uint8_t k_no_roster_index = 255;

// A worker pawn (Employee_Base_C) on the host. Its poses and animations come as AiTransforms,
// CustomerAnim and CustomerMontage under the same id. The class path is the whole look.
struct WorkerSpawnMsg
{
    static constexpr MsgType k_type = MsgType::WorkerSpawn;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId id{k_no_entity};
    std::string pawn_class;
    std::string name;                      // the pawn's object name, to pair it with a copy in the client's save
    std::uint8_t index{k_no_roster_index}; // place in ShiftsManager.OwnedEmployees
    bool fresh{};                          // appeared after the session began; a joiner's save can't hold it
    Vec3 pos;
    Rot3 rot;

    static constexpr auto k_fields =
        std::tuple{&WorkerSpawnMsg::id,    &WorkerSpawnMsg::pawn_class, &WorkerSpawnMsg::name, &WorkerSpawnMsg::index,
                   &WorkerSpawnMsg::fresh, &WorkerSpawnMsg::pos,        &WorkerSpawnMsg::rot};
    bool valid() const { return id != k_no_entity && !pawn_class.empty() && plausible_pos(pos) && finite_rot(rot); }
};

// A worker pawn no longer exists on the host (fired, or its pawn was removed).
struct WorkerGoneMsg
{
    static constexpr MsgType k_type = MsgType::WorkerGone;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId id{k_no_entity};

    static constexpr auto k_fields = std::tuple{&WorkerGoneMsg::id};
    bool valid() const { return id != k_no_entity; }
};

// Upper bound for a worker's energy as GetEnergy reports it.
inline constexpr std::int32_t k_max_worker_energy = 100000;

// A worker's energy on the host (AICharacterBase:GetEnergy), the one stat with no reflected field to mirror.
struct WorkerEnergyMsg
{
    static constexpr MsgType k_type = MsgType::WorkerEnergy;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId id{k_no_entity};
    std::int32_t energy{};
    std::uint32_t seq{}; // the host's count of these; an older one than the last seen for the worker is dropped

    static constexpr auto k_fields = std::tuple{&WorkerEnergyMsg::id, &WorkerEnergyMsg::energy, &WorkerEnergyMsg::seq};
    bool valid() const { return id != k_no_entity && energy >= 0 && energy <= k_max_worker_energy; }
};

// A job slot with nothing assigned.
inline constexpr std::uint8_t k_job_none = 255;
inline constexpr std::size_t k_max_worker_jobs = 2;
inline constexpr std::size_t k_max_roster_workers = 64;
inline constexpr std::size_t k_max_job_path = 200;

// One of a worker's two job slots (FAssignedTasksInfo): the EEmployeeTask, whether it is switched on, and the
// job class as the game keeps it (a soft class path).
struct WorkerJob
{
    std::uint8_t task{k_job_none};
    bool active{};
    std::string path;

    static constexpr auto k_fields = std::tuple{&WorkerJob::task, &WorkerJob::active, &WorkerJob::path};
    bool valid() const { return path.size() <= k_max_job_path; }
    bool operator==(const WorkerJob&) const = default;
};

// What the schedule tab shows for one worker (UEmployeeShift and the pawn's wage owed).
struct WorkerPlan
{
    NetId id{k_no_entity}; // the worker's id from WorkerSpawn
    std::uint8_t shift{};  // EShiftType
    bool autopay{};
    std::uint8_t priority{}; // CurrentTaskPriority
    float owed{};            // AICharacterBase.CurrentMoneyEarned
    std::vector<WorkerJob> jobs;

    static constexpr auto k_fields = std::tuple{&WorkerPlan::id,       &WorkerPlan::shift, &WorkerPlan::autopay,
                                                &WorkerPlan::priority, &WorkerPlan::owed,  &WorkerPlan::jobs};
    bool valid() const
    {
        return id != k_no_entity && shift <= 1 && priority < k_max_worker_jobs && std::isfinite(owed) && owed >= 0.f &&
               owed < 1.0e9f && jobs.size() <= k_max_worker_jobs;
    }
    bool operator==(const WorkerPlan&) const = default;
};

// Host: the whole roster as the schedule tab lists it, on every change and to joiners. Each entry is a
// worker WorkerSpawn announced; the client's own list is made to match.
struct WorkerRosterMsg
{
    static constexpr MsgType k_type = MsgType::WorkerRoster;
    static constexpr Direction k_dir = Direction::ToClient;
    std::vector<WorkerPlan> workers;

    static constexpr auto k_fields = std::tuple{&WorkerRosterMsg::workers};
    bool valid() const { return workers.size() <= k_max_roster_workers; }
    bool operator==(const WorkerRosterMsg&) const = default;
};

} // namespace gsscoop::core
