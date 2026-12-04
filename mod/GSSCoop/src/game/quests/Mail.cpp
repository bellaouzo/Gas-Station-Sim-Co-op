#include "Mail.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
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

bool g_bad_layout_logged = false;

template <class T> T* field(UObject* obj, const wchar_t* name)
{
    return obj ? obj->GetValuePtrByPropertyNameInChain<T>(name) : nullptr;
}

RawArray* history(UObject* game_state)
{
    FProperty* prop = game_state ? game_state->GetPropertyByNameInChain(STR("QuestHistory")) : nullptr;
    if (!prop || !prop->IsA<FArrayProperty>())
    {
        return nullptr;
    }
    FProperty* inner = static_cast<FArrayProperty*>(prop)->GetInner();
    if (!inner || static_cast<std::size_t>(inner->GetSize()) != sizeof(RawQuestHistory))
    {
        if (!std::exchange(g_bad_layout_logged, true))
        {
            log_error(k_system, "the mail history is not laid out as expected; mail read state isn't shared");
        }
        return nullptr;
    }
    auto* arr = prop->ContainerPtrToValuePtr<RawArray>(game_state);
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
        auto* entry = field<RawQuestHistory>(widget, STR("MailStruct"));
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

bool Mail::clear_notification(double now)
{
    UObject* manager = m_cache.find(L"GSS_NotificationManager_WBP_C", now);
    const auto* lines = field<RawArray>(manager, STR("Notifications"));
    for (std::int32_t i = 0; lines && lines->data && i < lines->num; ++i)
    {
        UObject* line = reinterpret_cast<UObject* const*>(lines->data)[i];
        const auto* type = field<std::uint8_t>(line, STR("NotificationType"));
        const auto* character = field<std::uint8_t>(line, STR("SpecialCharacterType"));
        if (!type || !character || *type != k_show_mail || *character != k_default_character || line->IsUnreachable())
        {
            continue;
        }
        FunctionCall remove(manager, STR("RemoveNotification"));
        return remove.set<UObject*>("Notification", line) && remove.invoke();
    }
    return false;
}

std::string Mail::red_dot_left(const std::vector<std::string>& mails, double now)
{
    const auto* tags = field<RawArray>(m_cache.find(L"GSS_NewHud", now), STR("CurrentRedDotTags"));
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
        const auto* tag = field<FName>(defaults, STR("RedDotTag"));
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
