#include "SideNotifications.h"

#include "game/engine/CachedObject.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"

#include <Unreal/UObject.hpp>

namespace gsscoop::game::notice
{
namespace
{

using namespace RC::Unreal;

constexpr std::uint8_t k_default_character = 0; // ESpecialCharacterType::DEFAULT

const Prop<RawArray> k_lines{L"Notifications"};
const Prop<std::uint8_t> k_line_type{L"NotificationType"};
const Prop<std::uint8_t> k_line_character{L"SpecialCharacterType"};

} // namespace

UObject* find_manager()
{
    return first_live_of(L"GSS_NotificationManager_WBP_C");
}

std::vector<UObject*> find_lines(UObject* manager, std::uint8_t type)
{
    std::vector<UObject*> out;
    const RawArray* lines = k_lines.ptr(manager);
    for (std::int32_t i = 0; lines && lines->data && i < lines->num; ++i)
    {
        UObject* line = reinterpret_cast<UObject* const*>(lines->data)[i];
        const auto t = k_line_type.get(line);
        const auto c = k_line_character.get(line);
        if (t && c && *t == type && *c == k_default_character && !line->IsUnreachable())
        {
            out.push_back(line);
        }
    }
    return out;
}

UObject* find_line(UObject* manager, std::uint8_t type)
{
    const auto lines = find_lines(manager, type);
    return lines.empty() ? nullptr : lines.front();
}

bool create(UObject* manager, std::uint8_t type)
{
    FunctionCall call(manager, STR("CreateNotification"));
    return call.set<bool>("bShow", true) && call.set<std::uint8_t>("NotificationType", type) &&
           call.set<std::uint8_t>("CharacterType", k_default_character) && call.invoke();
}

bool remove(UObject* manager, UObject* line)
{
    FunctionCall call(manager, STR("RemoveNotification"));
    const bool dropped = call.set<UObject*>("Notification", line) && call.invoke();
    // RemoveNotification alone left the line on screen, out of the manager's list, and the next
    // CreateNotification added a second line under it. The game itself never calls it.
    FunctionCall off(line, STR("RemoveFromParent"));
    return off.invoke() && dropped;
}

} // namespace gsscoop::game::notice
