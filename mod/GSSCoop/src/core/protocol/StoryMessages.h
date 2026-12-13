#pragma once
// Story moments of the tutorial that the game only shows the player who started them: the uncle's phone
// calls and the prologue's biker scene (docs/systems/quests.md); part of the Message variant.
#include "Checks.h"
#include "core/Types.h"
#include "MsgType.h"

#include <cmath>
#include <cstdint>
#include <tuple>

namespace gsscoop::core
{

// EPhoneCallType: PHONE_NOTIFICATION 0 to PHONE_SEAN_FIRST 9; NOT_SET is 10.
inline constexpr std::uint8_t k_phone_call_not_set = 10;

inline bool valid_phone_call(std::uint8_t type)
{
    return type < k_phone_call_not_set;
}

enum class StoryCueKind : std::uint8_t
{
    PhoneCall = 1,   // arg: the EPhoneCallType, flag: the uncle's shelf animation after it
    PrologueEnd = 2, // the biker scene (Player_AnimationManager_C:PrologueEnd); flag: spot and yaw are set
    CallClosed = 3,  // arg: the EPhoneCallType whose widget a player closed
};

// A story moment one player's game played. A client sends it to the host, which plays it and passes it on
// to the other clients with the player who started it. spot and yaw are where that player stood.
struct StoryCueMsg
{
    static constexpr MsgType k_type = MsgType::StoryCue;
    static constexpr Direction k_dir = Direction::Both;
    StoryCueKind kind{StoryCueKind::PhoneCall};
    std::uint8_t arg{};
    bool flag{};
    PlayerId player{k_no_player};
    Vec3 spot{};
    float yaw{};

    static constexpr auto k_fields = std::tuple{&StoryCueMsg::kind,   &StoryCueMsg::arg,  &StoryCueMsg::flag,
                                                &StoryCueMsg::player, &StoryCueMsg::spot, &StoryCueMsg::yaw};
    bool valid() const
    {
        if (!plausible_pos(spot) || !std::isfinite(yaw))
        {
            return false;
        }
        switch (kind)
        {
        case StoryCueKind::PhoneCall:
            return valid_phone_call(arg);
        case StoryCueKind::PrologueEnd:
            return arg == 0;
        case StoryCueKind::CallClosed:
            return valid_phone_call(arg) && !flag;
        }
        return false;
    }
};

// Host: whether its phone booth rings, and the customer id of its VIP (k_no_entity for none). On change and
// to joiners.
struct StoryStateMsg
{
    static constexpr MsgType k_type = MsgType::StoryState;
    static constexpr Direction k_dir = Direction::ToClient;
    bool ringing{};
    NetId vip{k_no_entity};

    static constexpr auto k_fields = std::tuple{&StoryStateMsg::ringing, &StoryStateMsg::vip};
    bool operator==(const StoryStateMsg&) const = default;
};

} // namespace gsscoop::core
