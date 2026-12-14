#pragma once
// Text chat (docs/systems/ui.md, "Chat"). A client sends its line to the host; the host cleans it, holds back
// a player who sends too fast and passes it to every client with the sender's id, its own lines included.
// Each machine keeps the recent lines for the HUD's chat panel, with join and leave lines from the player
// list. Game thread only.
#include "ChatBox.h"
#include "core/Every.h"
#include "core/protocol/ChatMessages.h"
#include "core/sync/ChatSync.h"
#include "game/SyncSystem.h"
#include "platform/KeyNames.h"

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace gsscoop::platform
{
struct Config;
} // namespace gsscoop::platform

namespace gsscoop::game
{

class ChatShare final : public SyncSystem
{
  public:
    // config must outlive this; ShowChat is read from it
    explicit ChatShare(const platform::Config& config) : m_config(config) {}

    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void detach() override;
    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn, double now) override;
    void tick(SyncContext& ctx) override;
    void on_left(SyncContext& ctx, core::PlayerId id) override;
    std::string dump() const override;

    // The Chat key went down. The box opens once it is let go, so the key's own letter isn't typed into it.
    void request_open(const platform::KeyChord& key);
    // The box is open, or still giving the game its input back.
    bool box_open() const { return m_box.is_open(); }
    std::vector<core::ChatLineView> lines(double now) const;

  private:
    bool shown() const;
    void on_say(SyncContext& ctx, core::PlayerId from, const core::ChatSayMsg& msg);
    void on_line(SyncContext& ctx, const core::ChatLineMsg& msg);
    void on_refused(SyncContext& ctx, const core::ChatRefusedMsg& msg);
    void say(SyncContext& ctx, const std::string& typed);
    // Host: a cleaned line from sender, to every client and this screen.
    void pass_on(SyncContext& ctx, core::PlayerId sender, std::string text);
    void add(core::PlayerId sender, std::string text, double now);
    void notice(std::string text, double now);
    void follow_players(SyncContext& ctx);
    std::string name_of(core::PlayerId id) const;

    const platform::Config& m_config;
    ChatBox m_box;
    core::ChatLog m_log;
    core::ChatRateLimit m_limit;
    core::ChatRoster m_roster;
    std::map<core::PlayerId, std::string> m_names;
    std::optional<platform::KeyChord> m_open_key; // pressed, waiting to be let go
    std::vector<std::string> m_typed;             // sent from the box, for the next tick
    core::Every m_players{0.5};
    double m_now{};
    bool m_told_broken{};
    std::size_t m_sent{};
    std::size_t m_passed{};
    std::size_t m_refused{};
};

} // namespace gsscoop::game
