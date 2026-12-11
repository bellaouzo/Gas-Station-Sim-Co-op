#include "Mail.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "mail";
// ENotificationType::ShowMail, ESpecialCharacterType::DEFAULT
constexpr std::uint8_t k_show_mail = 14;
constexpr std::uint8_t k_default_character = 0;

// FQuestHistory: TSubclassOf<UGSSMail> Mail, FTimeStruct TimeHistory, bool Opened.
struct RawQuestHistory
{
    UObject* mail;
    std::uint8_t time[0x10];
    bool opened;
    std::uint8_t pad[7];
};
static_assert(sizeof(RawQuestHistory) == 0x20);
static_assert(offsetof(RawQuestHistory, opened) == 0x18);

const std::initializer_list<EntryField> k_history_fields{{L"Mail", 0x0, 8}, {L"Opened", 0x18, 1}};
const ArrayLayout k_history{L"QuestHistory", sizeof(RawQuestHistory), k_history_fields};
const Prop<RawQuestHistory> k_mail_entry{L"MailStruct", k_history_fields}; // PC_Mail_Position_C
// GSS_NotificationManager_WBP_C and its lines
const Prop<RawArray> k_notifications{L"Notifications"};
const Prop<std::uint8_t> k_notification_type{L"NotificationType"};
const Prop<std::uint8_t> k_notification_character{L"SpecialCharacterType"};
const Prop<RawArray> k_red_dot_tags{L"CurrentRedDotTags"}; // GSS_NewHud
const Prop<FName> k_red_dot_tag{L"RedDotTag"};             // a mail class's defaults
const LayoutTable k_layout{"mail read state", {{L"/Script/GSS2.GSSGameState", {&k_history}}}};

RawArray* history(UObject* game_state)
{
    RawArray* arr = k_history.array(game_state);
    return arr && arr->data && arr->num > 0 && arr->num <= 10000 ? arr : nullptr;
}

std::string mail_path(UObject* mail_class)
{
    return mail_class ? narrow(mail_class->GetPathName()) : std::string{};
}

bool listed(const std::vector<std::string>& mails, const std::string& path)
{
    return std::find(mails.begin(), mails.end(), path) != mails.end();
}

// An open PC mail tab keeps its own copy of each entry and draws the read icon from it.
void refresh_mail_widgets(const std::vector<std::string>& mails)
{
    std::vector<UObject*> found;
    UObjectGlobals::FindAllOf(STR("PC_Mail_Position"), found);
    for (UObject* widget : found)
    {
        RawQuestHistory* entry = k_mail_entry.ptr(widget);
        if (!entry || entry->opened || widget->IsUnreachable() || !listed(mails, mail_path(entry->mail)))
        {
            continue;
        }
        entry->opened = true;
        FunctionCall refresh(widget, STR("RefreshImage"));
        refresh.invoke();
    }
}

} // namespace

bool Mail::check_layout(std::string_view system) const
{
    return game::check_layout(system, k_layout);
}

std::vector<core::MailEntry> Mail::read(double now)
{
    std::vector<core::MailEntry> out;
    const RawArray* arr = history(m_cache.find(L"GSSGameState", now));
    if (!arr)
    {
        return out;
    }
    const auto* items = reinterpret_cast<const RawQuestHistory*>(arr->data);
    for (std::int32_t i = 0; i < arr->num; ++i)
    {
        std::string path = mail_path(items[i].mail);
        if (!path.empty())
        {
            out.push_back(core::MailEntry{std::move(path), items[i].opened});
        }
    }
    return out;
}

int Mail::mark_read(const std::vector<std::string>& mails, double now)
{
    RawArray* arr = history(m_cache.find(L"GSSGameState", now));
    if (!arr || mails.empty())
    {
        return 0;
    }
    int changed = 0;
    auto* items = reinterpret_cast<RawQuestHistory*>(arr->data);
    for (std::int32_t i = 0; i < arr->num; ++i)
    {
        if (!items[i].opened && listed(mails, mail_path(items[i].mail)))
        {
            items[i].opened = true;
            ++changed;
        }
    }
    if (changed > 0)
    {
        refresh_mail_widgets(mails);
    }
    return changed;
}

UObject* Mail::mail_notification(UObject* manager) const
{
    const RawArray* lines = k_notifications.ptr(manager);
    for (std::int32_t i = 0; lines && lines->data && i < lines->num; ++i)
    {
        UObject* line = reinterpret_cast<UObject* const*>(lines->data)[i];
        const std::uint8_t* type = k_notification_type.ptr(line);
        const std::uint8_t* character = k_notification_character.ptr(line);
        if (type && character && *type == k_show_mail && *character == k_default_character && !line->IsUnreachable())
        {
            return line;
        }
    }
    return nullptr;
}

bool Mail::clear_notification(double now)
{
    UObject* manager = m_cache.find(L"GSS_NotificationManager_WBP_C", now);
    if (!mail_notification(manager))
    {
        return false;
    }
    // The game's own way to take a side notification down, as its tasks do; one call per count it shows.
    for (int i = 0; i < k_max_notification_calls && mail_notification(manager); ++i)
    {
        FunctionCall hide(manager, STR("CreateNotification"));
        if (!hide.set<bool>("bShow", false) || !hide.set<std::uint8_t>("NotificationType", k_show_mail) ||
            !hide.set<std::uint8_t>("CharacterType", k_default_character) || !hide.invoke())
        {
            break;
        }
    }
    // RemoveNotification alone left the line on screen, so it is taken off its box too.
    if (UObject* line = mail_notification(manager))
    {
        FunctionCall remove(manager, STR("RemoveNotification"));
        if (remove.set<UObject*>("Notification", line))
        {
            remove.invoke();
        }
        FunctionCall detach(line, STR("RemoveFromParent"));
        detach.invoke();
    }
    return true;
}

std::string Mail::red_dot_left(const std::vector<std::string>& mails, double now)
{
    const RawArray* tags = k_red_dot_tags.ptr(m_cache.find(L"GSS_NewHud", now));
    const RawArray* arr = history(m_cache.find(L"GSSGameState", now));
    if (!tags || !tags->data || !arr)
    {
        return {};
    }
    const auto* names = reinterpret_cast<const FName*>(tags->data);
    const auto* items = reinterpret_cast<const RawQuestHistory*>(arr->data);
    for (std::int32_t i = 0; i < arr->num; ++i)
    {
        auto* cls = static_cast<UClass*>(items[i].mail);
        UObject* defaults = cls ? static_cast<UObject*>(cls->GetClassDefaultObject()) : nullptr;
        const FName* tag = k_red_dot_tag.ptr(defaults);
        if (!tag || !*tag || !listed(mails, mail_path(cls)))
        {
            continue;
        }
        if (std::any_of(names, names + tags->num, [&](const FName& n) { return n == *tag; }))
        {
            return narrow(tag->ToString());
        }
    }
    return {};
}

} // namespace gsscoop::game
