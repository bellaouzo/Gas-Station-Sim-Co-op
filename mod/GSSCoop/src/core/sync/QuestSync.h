#pragma once
// Quest lines owned by the host (docs/systems/quests.md, "Implemented"). The host sends its lines; a
// client catches its own up to them and reports the objective work its player did.
#include "core/protocol/QuestMessages.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

namespace gsscoop::core
{

// Host: the lines last sent.
class QuestBroadcast
{
  public:
    // true when they differ from the last call's, which is then forgotten
    bool changed(const std::vector<QuestLine>& lines);
    void reset() { m_last.reset(); }

  private:
    std::optional<std::vector<QuestLine>> m_last;
};

enum class QuestStep
{
    None,
    SetProgress, // same objective, take the host's count
    FinishLocal, // the host is past this objective: finish it here without its rewards
    Ahead,       // this machine is past the host's objective; wait for the host
    Missing,     // this machine doesn't run the line
};

// Client: what to do to the local line to match the host's. host_done_here is whether this game's
// finished objectives hold the host's current one. Quest indices don't give the play order (a quest added
// in an update sits early in QuestOrder but runs later), so only objectives of one quest are ordered by index.
QuestStep plan_line(const QuestLine& host, const QuestLine* local, bool host_done_here);

// Client: one finish per local objective, and a bounded number toward one host objective, so a line that
// never reaches the host's objective doesn't run on.
class QuestCatchUp
{
  public:
    static constexpr int k_max_steps = 10;

    bool allow(const std::string& line, const std::string& host_objective, const std::string& local_objective);
    void reset() { m_lines.clear(); }

  private:
    struct Track
    {
        std::string target;
        std::string last;
        int steps{};
    };
    std::map<std::string, Track> m_lines;
};

const QuestLine* find_line(std::span<const QuestLine> lines, const std::string& line);

struct QuestVerdict
{
    enum class Kind
    {
        Ignore,
        AddProgress,
        Finish,
    };
    Kind kind{Kind::Ignore};
    std::int32_t added{};
};

// Host: a client's report counts only toward the objective the host is on, and never past its maximum.
QuestVerdict judge_report(const QuestReportMsg& report, std::span<const QuestLine> lines);

// Client: counts its own game added to an objective since the host's value was last written.
class QuestProgressWatch
{
  public:
    void set_known(const std::string& objective, std::int32_t progress);
    // How much the count rose since the last known value, which then becomes this one. Nothing for the
    // first reading of an objective.
    std::optional<std::int32_t> observe(const std::string& objective, std::int32_t progress);
    // A rise was reported and the host hasn't answered yet: don't put the count back down meanwhile.
    bool awaiting(const std::string& objective) const;
    // Every host state answers the reports sent before it.
    void host_state_arrived() { m_awaiting.clear(); }
    void reset();

  private:
    std::map<std::string, std::int32_t> m_known;
    std::set<std::string> m_awaiting;
};

// Client: a watch-sequence objective the host has finished is finished here only once this game's own
// sequence is over, since cutting it may leave input or the HUD off. Waits count from the first ask.
class SequenceHold
{
  public:
    static constexpr double k_start_grace = 3.0; // no player yet: it may be waiting for the player
    static constexpr double k_margin = 3.0;
    static constexpr double k_unknown_length = 15.0;

    struct State
    {
        bool has_player{};
        bool playing{};
        double length{}; // seconds, 0 when unknown
    };

    // true: don't finish it yet
    bool hold(const std::string& objective, const State& state, double now);
    void reset() { m_since.clear(); }

  private:
    std::map<std::string, double> m_since;
};

} // namespace gsscoop::core
