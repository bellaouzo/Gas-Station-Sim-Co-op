#include "WorkerPairing.h"

#include <algorithm>
#include <set>
#include <tuple>

namespace gsscoop::core
{
namespace
{

struct Candidate
{
    bool name_differs;
    bool index_differs;
    float distance;
    NetId id;
    EntityHandle handle;
};

float squared_distance(const Vec3& a, const Vec3& b)
{
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    const float dz = a.z - b.z;
    return dx * dx + dy * dy + dz * dz;
}

} // namespace

std::vector<WorkerPair> pair_workers(const std::vector<WorkerWant>& wants, const std::vector<WorkerHave>& haves)
{
    std::vector<Candidate> candidates;
    for (const auto& want : wants)
    {
        for (const auto& have : haves)
        {
            if (want.pawn_class != have.pawn_class)
            {
                continue;
            }
            const bool name_same = !want.name.empty() && want.name == have.name;
            const bool index_same = want.index != k_no_roster_index && want.index == have.index;
            candidates.push_back({!name_same, !index_same, squared_distance(want.pos, have.pos), want.id, have.handle});
        }
    }
    std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
        return std::tie(a.name_differs, a.index_differs, a.distance, a.id, a.handle) <
               std::tie(b.name_differs, b.index_differs, b.distance, b.id, b.handle);
    });
    std::vector<WorkerPair> out;
    std::set<NetId> used_ids;
    std::set<EntityHandle> used_handles;
    for (const auto& c : candidates)
    {
        if (used_ids.contains(c.id) || used_handles.contains(c.handle))
        {
            continue;
        }
        used_ids.insert(c.id);
        used_handles.insert(c.handle);
        out.push_back({c.id, c.handle});
    }
    return out;
}

} // namespace gsscoop::core
