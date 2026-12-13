#pragma once
// Host: credits the personal stats its game adds while applying another player's serve to that player
// (docs/systems/stats.md). Game thread only.
#include "core/Types.h"

#include <vector>

namespace gsscoop::game
{

// Takes the credits; StatsShare while it runs on the host.
class StatCreditSink
{
  public:
    // Each of `players` gets all of it; with `host_keeps` the host counts it too.
    virtual bool open_credit(std::vector<core::PlayerId> players, bool host_keeps) = 0;
    virtual void close_credit() = 0;

  protected:
    ~StatCreditSink() = default;
};

void set_stat_credit_sink(StatCreditSink* sink);
StatCreditSink* stat_credit_sink();

// Put one around the game call that finishes a serve `player` made. Does nothing without a sink.
class StatCreditScope
{
  public:
    explicit StatCreditScope(core::PlayerId player);
    // Work several players shared, such as a garage job.
    StatCreditScope(std::vector<core::PlayerId> players, bool host_keeps);
    ~StatCreditScope();
    StatCreditScope(const StatCreditScope&) = delete;
    StatCreditScope& operator=(const StatCreditScope&) = delete;

    bool open() const { return m_sink != nullptr; }

  private:
    StatCreditSink* m_sink{};
};

} // namespace gsscoop::game
