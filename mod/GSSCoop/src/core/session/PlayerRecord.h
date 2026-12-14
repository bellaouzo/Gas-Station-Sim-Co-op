#pragma once
// Host: what it keeps of each client's own state, to give back when that player returns after a lost
// connection or a crash, or in a later session of the same save (docs/systems/save.md, "Per-player records").
#include "core/protocol/ActionMessages.h"
#include "core/protocol/PlayerMessages.h"
#include "core/Types.h"

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::core
{

// Client: the fuel in its own jerry can, which lives in its game state, not in the host's world.
inline constexpr ActionId k_action_can_fuel = 197;

Bytes encode_can_fuel(float fuel);
std::optional<float> decode_can_fuel(std::span<const std::uint8_t> data);

// What a client sends in its Hello to be known again: its Steam id, or without Steam one made from its name.
std::uint64_t player_key(std::uint64_t steam_id, std::string_view name);

// "/Game/Items/JerryCan_BP.JerryCan_BP_C" as "JerryCan_BP_C"
std::string short_class(std::string_view path);

struct PlayerRecord
{
    std::uint64_t key{};
    std::string name;
    std::optional<Pose> pose;       // pos and rot; vel is not kept
    std::string held_tool;          // the key item in its hands, empty for none
    std::vector<std::string> tools; // key items seen in its hands, in the order first seen
    std::vector<NetId> items;       // this session only: shared items it held when its connection dropped
    std::vector<TrunkItem> cards;   // collectible cards it looted from trunks, one entry per class
    std::optional<float> can_fuel;  // in its jerry can, as its game last reported

    // Notes the tool in its hands now; empty for none.
    void hold_tool(const std::string& tool);
    void add_cards(const std::vector<TrunkItem>& looted);
};

class PlayerBook
{
  public:
    // The record for key, made if missing; the name is updated.
    PlayerRecord& at(std::uint64_t key, const std::string& name);
    const PlayerRecord* find(std::uint64_t key) const;
    PlayerRecord* find(std::uint64_t key);
    // Item ids name nothing once a session ends.
    void end_session();
    void clear() { m_records.clear(); }
    // Replaces every record, as read from a save's file.
    void load(std::vector<PlayerRecord> records);
    bool empty() const { return m_records.empty(); }
    const std::map<std::uint64_t, PlayerRecord>& records() const { return m_records; }

  private:
    std::map<std::uint64_t, PlayerRecord> m_records;
};

// The records as the text file kept beside a save; item ids are left out.
std::string format_records(const PlayerBook& book);
// Lines it can't read are skipped, and records without a key.
std::vector<PlayerRecord> parse_records(std::string_view text);

// items: those of record.items still lying untouched, to be handed back.
PlayerRestoreMsg restore_msg(const PlayerRecord& record, bool rejoined, std::vector<NetId> items);
// Nothing in it to give back.
bool restores_nothing(const PlayerRestoreMsg& msg);
// "player 2 'Joel' gets back its spot, 3 tools and the JerryCan_BP_C it held" (the host's log line).
// item_classes: the classes of msg.items.
std::string describe_restore(PlayerId id, const std::string& name, const PlayerRestoreMsg& msg,
                             const std::vector<std::string>& item_classes);

} // namespace gsscoop::core
