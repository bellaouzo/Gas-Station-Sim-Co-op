#pragma once
// The pure part of text chat (docs/systems/ui.md, "Chat"): what a line may hold, how often a player may send
// one, who came and went, and which lines are on screen.
#include "core/protocol/ChatMessages.h"
#include "core/Types.h"

#include <cstddef>
#include <deque>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gsscoop::core
{

// The line as it is sent and shown: valid UTF-8 (a broken byte becomes '?'), no control or text direction
// characters, runs of spaces made one, trimmed, and cut to k_max_chat_bytes between characters. Empty when
// nothing is left.
std::string clean_chat_text(std::string_view text);

// Host: each player may send a few lines at once, then one every k_refill_seconds.
class ChatRateLimit
{
  public:
    static constexpr double k_burst = 4.0;
    static constexpr double k_refill_seconds = 1.5;

    bool allow(PlayerId id, double now);
    void forget(PlayerId id) { m_buckets.erase(id); }
    void clear() { m_buckets.clear(); }

  private:
    struct Bucket
    {
        double tokens{};
        double at{};
    };

    std::map<PlayerId, Bucket> m_buckets;
};

struct ChatLine
{
    PlayerId sender{k_no_player}; // k_no_player for a notice: a join, a leave, a line that wasn't sent
    std::string name;             // the sender's name when it was said
    std::string text;
    double at{};
};

struct ChatLineView
{
    PlayerId sender{k_no_player};
    std::string name;
    std::string text;
    float alpha{1.f};
};

// The recent lines. With the box closed a line shows for k_show_seconds, fading over the last k_fade_seconds;
// with it open the last k_open_lines show in full.
class ChatLog
{
  public:
    static constexpr std::size_t k_capacity = 50;
    static constexpr std::size_t k_closed_lines = 6;
    static constexpr std::size_t k_open_lines = 12;
    static constexpr double k_show_seconds = 12.0;
    static constexpr double k_fade_seconds = 2.0;

    void add(ChatLine line);
    // oldest first
    std::vector<ChatLineView> visible(double now, bool open) const;
    std::size_t size() const { return m_lines.size(); }
    void clear() { m_lines.clear(); }

  private:
    std::deque<ChatLine> m_lines;
};

// Who joined and left since the last call, from the session's player list (id and name).
class ChatRoster
{
  public:
    struct Change
    {
        PlayerId id{k_no_player};
        std::string name;
        bool joined{};
    };

    // The first list that isn't empty is only taken in: those players were there already.
    std::vector<Change> update(const std::vector<std::pair<PlayerId, std::string>>& players);
    void clear();

  private:
    std::map<PlayerId, std::string> m_players;
    bool m_seen{};
};

} // namespace gsscoop::core
