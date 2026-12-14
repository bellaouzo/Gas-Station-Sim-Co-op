#pragma once
// Host: keeps a record of each client's own state (where it stands, the tools it used, what it held when
// its connection dropped) and sends it back when that player joins this world again. Client: applies it.
// docs/systems/save.md, "Per-player records". Game thread only.
#include "core/Every.h"
#include "core/session/PlayerRecord.h"
#include "game/quests/KeyItemGrant.h"
#include "game/SyncSystem.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace gsscoop::game
{

class ItemShare;
class PuppetManager;
class ToolCarry;

class PlayerRecords final : public SyncSystem
{
  public:
    PlayerRecords(const PuppetManager& puppets, ItemShare& items, const ToolCarry& tools)
        : m_puppets(puppets), m_items(items), m_tools(tools)
    {
    }

    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    void on_left(SyncContext& ctx, core::PlayerId id) override; // host
    std::string dump() const override;

    // Host: a slot held for a dropped player is free again; what it held stays with the host.
    void on_slot_released(const core::ev::SlotReleased& e);
    // Records belong to the world in memory; they outlive sessions until a map loads.
    void on_load_map() { m_book.clear(); }

  private:
    static constexpr double k_refresh_interval = 1.0;
    static constexpr double k_apply_timeout = 30.0;

    void refresh(SyncContext& ctx);
    void note(core::PlayerRecord& record, core::PlayerId id) const;
    std::string name_of(const core::Session& session, core::PlayerId id) const;
    void on_restore(const core::PlayerRestoreMsg& msg, double now); // client
    void apply(double now);                                         // client
    bool give_tools(double now);
    bool give_items(double now);
    void finish();

    const PuppetManager& m_puppets;
    ItemShare& m_items;
    const ToolCarry& m_tools;
    core::PlayerBook m_book;                        // host
    std::map<core::PlayerId, std::uint64_t> m_keys; // host: players in the session
    std::map<core::PlayerId, std::uint64_t> m_held; // host: dropped players whose slot is held
    core::Every m_refresh{k_refresh_interval};
    std::optional<core::PlayerRestoreMsg> m_restore; // client: being applied
    double m_restore_until{};
    bool m_moved{};
    std::size_t m_next_tool{};
    std::size_t m_tools_given{};
    std::vector<std::string> m_picked;
    std::vector<std::string> m_problems;
    KeyItemGrant m_grants;
};

} // namespace gsscoop::game
