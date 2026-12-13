#pragma once
// For a value that replaces the one sent before it (a carried pose, a gauge). While it keeps changing it
// goes out on the unreliable channel, where a lost packet holds nothing up; once it stops, the last value
// is sent again reliable, so the resting value always arrives. The two channels are not ordered against
// each other, so each message carries a sequence number and the receiver drops what is older.
#include "core/Transport.h"

#include <cstdint>
#include <map>
#include <vector>

namespace gsscoop::core
{

class StreamSettle
{
  public:
    static constexpr double k_quiet = 0.5;

    explicit constexpr StreamSettle(double quiet = k_quiet) : m_quiet(quiet) {}

    // A change the receiver must not miss: a start, a stop, another item.
    Channel event();
    // One more value of something that is moving.
    Channel moving(double now);
    // A changed value with no telling which kind: on its own it counts as an event, within the quiet time
    // of the change before it as moving.
    Channel changed(double now);
    // True once, when the newest value went out unreliable and nothing followed for the quiet time. The
    // caller then sends the value again, reliable.
    bool settled(double now);
    void reset();

  private:
    double m_quiet;
    double m_last{};
    bool m_sent{};
    bool m_loose{}; // the newest value went out unreliable
};

// One StreamSettle per key, for values kept per player, station or worker.
template <class Key> class StreamSet
{
  public:
    explicit StreamSet(double quiet = StreamSettle::k_quiet) : m_quiet(quiet) {}

    Channel event(const Key& key) { return at(key).event(); }
    Channel moving(const Key& key, double now) { return at(key).moving(now); }
    Channel changed(const Key& key, double now) { return at(key).changed(now); }
    // The keys whose value has to go out again, reliable.
    std::vector<Key> settled(double now)
    {
        std::vector<Key> out;
        for (auto& [key, stream] : m_streams)
        {
            if (stream.settled(now))
            {
                out.push_back(key);
            }
        }
        return out;
    }
    void forget(const Key& key) { m_streams.erase(key); }
    void clear() { m_streams.clear(); }

  private:
    StreamSettle& at(const Key& key) { return m_streams.try_emplace(key, m_quiet).first->second; }

    double m_quiet;
    std::map<Key, StreamSettle> m_streams;
};

// The receiver's side: tells a message that is older than the newest one seen from the same source.
template <class Key> class SeqGate
{
  public:
    // False for a message to drop. Numbers start at 1.
    bool newer(const Key& key, std::uint32_t seq)
    {
        std::uint32_t& last = m_last[key];
        if (seq <= last)
        {
            return false;
        }
        last = seq;
        return true;
    }
    void forget(const Key& key) { m_last.erase(key); }
    void clear() { m_last.clear(); }

  private:
    std::map<Key, std::uint32_t> m_last;
};

} // namespace gsscoop::core
