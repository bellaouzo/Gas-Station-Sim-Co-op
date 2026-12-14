#pragma once
// Random world events the host rolls: running GSSEvents, sandstorm ruins, Dennis, Elvis and the warehouse
// thief (docs/systems/events.md, quests.md); part of the Message variant.
#include "Checks.h"
#include "core/Types.h"
#include "MsgType.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

namespace gsscoop::core
{

// FTimeStruct as the game keeps it.
struct EventClock
{
    std::int32_t days{};
    std::int32_t hours{};
    std::int32_t minutes{};
    float time_of_day{};

    static constexpr auto k_fields =
        std::tuple{&EventClock::days, &EventClock::hours, &EventClock::minutes, &EventClock::time_of_day};
    bool valid() const { return days >= 0 && hours >= 0 && minutes >= 0 && std::isfinite(time_of_day); }
    bool operator==(const EventClock&) const = default;
};

// One GSSEvent running on the host, with its FGSSEventTime.
struct RunningEvent
{
    std::string event_class; // full class path
    EventClock current;
    EventClock max;

    static constexpr auto k_fields = std::tuple{&RunningEvent::event_class, &RunningEvent::current, &RunningEvent::max};
    bool valid() const { return !event_class.empty(); }
};

// Every mirrored event running on the host. Sent when the list changes and to joiners.
struct GameEventsMsg
{
    static constexpr MsgType k_type = MsgType::GameEvents;
    static constexpr Direction k_dir = Direction::ToClient;
    std::vector<RunningEvent> running;

    static constexpr auto k_fields = std::tuple{&GameEventsMsg::running};
};

// The ruin spawners (entity ids) that hold a ruin on the host. Sent on every change and to joiners.
struct RuinStateMsg
{
    static constexpr MsgType k_type = MsgType::RuinState;
    static constexpr Direction k_dir = Direction::ToClient;
    std::vector<NetId> with_ruin;

    static constexpr auto k_fields = std::tuple{&RuinStateMsg::with_ruin};
    bool valid() const
    {
        for (NetId id : with_ruin)
        {
            if (id == k_no_entity)
            {
                return false;
            }
        }
        return true;
    }
};

// Dennis (Customer_Denis_C), the graffiti artist Event_Denis_C sends, on the host. His poses and montages
// follow as AiTransforms and CustomerMontage under the same id. Sent when he appears and to joiners.
struct DennisSpawnMsg
{
    static constexpr MsgType k_type = MsgType::DennisSpawn;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId id{k_no_entity};
    std::string pawn_class;
    Vec3 pos;
    Rot3 rot;

    static constexpr auto k_fields =
        std::tuple{&DennisSpawnMsg::id, &DennisSpawnMsg::pawn_class, &DennisSpawnMsg::pos, &DennisSpawnMsg::rot};
    bool valid() const { return id != k_no_entity && !pawn_class.empty() && plausible_pos(pos) && finite_rot(rot); }
};

struct DennisGoneMsg
{
    static constexpr MsgType k_type = MsgType::DennisGone;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId id{k_no_entity};

    static constexpr auto k_fields = std::tuple{&DennisGoneMsg::id};
    bool valid() const { return id != k_no_entity; }
};

inline constexpr std::size_t k_max_sound_path = 255;

// A voice line the host's Dennis started: Customer_Denis_C:DenisSounds (on_pawn) or Dennis_Animbp_C:PlaySound.
struct DennisSoundMsg
{
    static constexpr MsgType k_type = MsgType::DennisSound;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId id{k_no_entity};
    std::string sound; // object path of the USoundBase
    bool interrupt{};
    bool on_pawn{};

    static constexpr auto k_fields =
        std::tuple{&DennisSoundMsg::id, &DennisSoundMsg::sound, &DennisSoundMsg::interrupt, &DennisSoundMsg::on_pawn};
    bool valid() const { return id != k_no_entity && !sound.empty() && sound.size() <= k_max_sound_path; }
};

// Elvis (ElvisNew_C), the ghost Event_Elvis_C sends at 22:00, on the host. His poses follow as AiTransforms
// under the same id. Sent when he appears and to joiners.
struct ElvisSpawnMsg
{
    static constexpr MsgType k_type = MsgType::ElvisSpawn;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId id{k_no_entity};
    std::string pawn_class;
    Vec3 pos;
    Rot3 rot;

    static constexpr auto k_fields =
        std::tuple{&ElvisSpawnMsg::id, &ElvisSpawnMsg::pawn_class, &ElvisSpawnMsg::pos, &ElvisSpawnMsg::rot};
    bool valid() const { return id != k_no_entity && !pawn_class.empty() && plausible_pos(pos) && finite_rot(rot); }
};

// The host's Elvis started fading out or is gone; the replica fades out too.
struct ElvisGoneMsg
{
    static constexpr MsgType k_type = MsgType::ElvisGone;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId id{k_no_entity};

    static constexpr auto k_fields = std::tuple{&ElvisGoneMsg::id};
    bool valid() const { return id != k_no_entity; }
};

inline constexpr std::size_t k_max_thief_items = 64;
inline constexpr std::size_t k_max_thief_text = 255;
inline constexpr std::int32_t k_max_thief_amount = 1'000'000;

// One line of the host's thief note: what WBP_ThiefLoot_C shows for one warehouse slot.
struct ThiefItem
{
    std::string name; // the slot's FName, shown as is
    std::string icon; // object path of its UTexture2D; empty for none
    std::int32_t amount{};

    static constexpr auto k_fields = std::tuple{&ThiefItem::name, &ThiefItem::icon, &ThiefItem::amount};
    bool valid() const
    {
        return !name.empty() && name.size() <= k_max_thief_text && icon.size() <= k_max_thief_text && amount > 0 &&
               amount <= k_max_thief_amount;
    }
    bool operator==(const ThiefItem&) const = default;
};

// What the host's warehouse thief took (Event_Thief_C, WBP_MagazineThief_C:StealProducts). The stock itself
// goes out through the warehouse sync; clients show the same note. Not sent to joiners.
struct ThiefLootMsg
{
    static constexpr MsgType k_type = MsgType::ThiefLoot;
    static constexpr Direction k_dir = Direction::ToClient;
    std::vector<ThiefItem> items;

    static constexpr auto k_fields = std::tuple{&ThiefLootMsg::items};
    bool valid() const { return !items.empty() && items.size() <= k_max_thief_items; }
};

} // namespace gsscoop::core
