#pragma once
#include "core/protocol/DigestMessages.h"
#include "core/Types.h"
#include "StockSync.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace gsscoop::core
{

// Items at 0 are left out: the host never sends them, so a client may or may not still list them.
std::uint32_t digest_stock(const std::map<NetId, StockCounts>& stores);
// The same for any order of ids.
std::uint32_t digest_ids(std::vector<NetId> ids);

// The parts both digests hold that differ by more than in-flight updates explain.
std::uint8_t compare(const StateDigest& host, const StateDigest& local);

// "money, shelves"
std::string part_names(std::uint8_t parts);

// Client: a part counts as out of sync only after it differs on two checks in a row, since an update
// still on its way makes one check differ. A part asked for k_max_requests times without ever matching
// again is dropped, so something the client's game won't take isn't asked for forever.
class DesyncTracker
{
  public:
    static constexpr int k_strikes = 2;
    static constexpr int k_max_requests = 3;

    struct Result
    {
        std::uint8_t request{};  // confirmed now; ask the host for these
        std::uint8_t given_up{}; // reached k_max_requests on this check
    };

    // checked: the parts compared this time; differing: those of them that differed
    Result observe(std::uint8_t checked, std::uint8_t differing);
    void reset();

  private:
    std::uint8_t m_strikes[8]{};
    std::uint8_t m_requests[8]{};
};

// Host: a player gets a resync at most once per interval. Shorter than the 20 s between a client's
// requests, or every second one would be dropped.
class ResyncLimiter
{
  public:
    static constexpr double k_interval = 15.0;

    bool allow(PlayerId player, double now);
    void forget(PlayerId player) { m_last.erase(player); }
    void reset() { m_last.clear(); }

  private:
    std::map<PlayerId, double> m_last;
};

} // namespace gsscoop::core
