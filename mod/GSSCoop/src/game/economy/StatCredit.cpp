#include "StatCredit.h"

#include <utility>

namespace gsscoop::game
{
namespace
{

StatCreditSink* g_sink{};

} // namespace

void set_stat_credit_sink(StatCreditSink* sink)
{
    g_sink = sink;
}

StatCreditSink* stat_credit_sink()
{
    return g_sink;
}

StatCreditScope::StatCreditScope(core::PlayerId player) : StatCreditScope(std::vector<core::PlayerId>{player}, false) {}

StatCreditScope::StatCreditScope(std::vector<core::PlayerId> players, bool host_keeps)
{
    if (g_sink && g_sink->open_credit(std::move(players), host_keeps))
    {
        m_sink = g_sink;
    }
}

StatCreditScope::~StatCreditScope()
{
    if (m_sink)
    {
        m_sink->close_credit();
    }
}

} // namespace gsscoop::game
