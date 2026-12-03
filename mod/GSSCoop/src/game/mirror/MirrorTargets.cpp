#include "MirrorTargets.h"

#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr double k_search_interval = 2.0;

int g_replay_depth = 0;

bool live(UObject* obj)
{
    return obj && !obj->IsUnreachable() && !obj->HasAnyFlags(RF_ClassDefaultObject) &&
           !obj->HasAnyFlags(RF_ArchetypeObject);
}

} // namespace

bool is_a(UObject* obj, std::wstring_view class_name)
{
    if (!obj)
    {
        return false;
    }
    for (UStruct* cls = obj->GetClassPrivate(); cls; cls = cls->GetSuperStruct())
    {
        if (cls->GetName() == class_name)
        {
            return true;
        }
    }
    return false;
}

UObject* SingletonCache::find(std::wstring_view class_name, double now)
{
    auto it = m_slots.find(class_name);
    if (it == m_slots.end())
    {
        it = m_slots.emplace(std::wstring(class_name), Slot{}).first;
    }
    Slot& slot = it->second;
    if (UObject* obj = slot.weak.Get(); live(obj))
    {
        return obj;
    }
    if (now < slot.next_search)
    {
        return nullptr;
    }
    slot.next_search = now + k_search_interval;
    std::vector<UObject*> found;
    UObjectGlobals::FindAllOf(std::wstring(class_name), found);
    for (UObject* obj : found)
    {
        if (live(obj))
        {
            slot.weak = FWeakObjectPtr(obj);
            return obj;
        }
    }
    return nullptr;
}

ReplayScope::ReplayScope()
{
    ++g_replay_depth;
}

ReplayScope::~ReplayScope()
{
    --g_replay_depth;
}

bool replaying()
{
    return g_replay_depth > 0;
}

} // namespace gsscoop::game
