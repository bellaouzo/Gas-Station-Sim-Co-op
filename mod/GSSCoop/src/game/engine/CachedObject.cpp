#include "CachedObject.h"

#include "ObjectLookup.h"

#include <string>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <vector>

namespace gsscoop::game
{

using namespace RC::Unreal;

bool live_instance(UObject* obj)
{
    return obj && !obj->IsUnreachable() && !obj->HasAnyInternalFlags(EInternalObjectFlags::PendingKill) &&
           !obj->HasAnyFlags(RF_ClassDefaultObject) && !obj->HasAnyFlags(RF_ArchetypeObject);
}

UObject* first_live_of(std::wstring_view class_name)
{
    std::vector<UObject*> found;
    find_all_of(std::wstring(class_name), found);
    for (UObject* obj : found)
    {
        if (live_instance(obj))
        {
            return obj;
        }
    }
    return nullptr;
}

UObject* CachedObject::cached() const
{
    UObject* obj = m_weak.Get();
    return obj && !obj->IsUnreachable() ? obj : nullptr;
}

UObject* SingletonCache::find(std::wstring_view class_name, double now)
{
    auto it = m_slots.find(class_name);
    if (it == m_slots.end())
    {
        it = m_slots.emplace(std::wstring(class_name), CachedObject()).first;
    }
    return it->second.get(now, [&] { return first_live_of(class_name); });
}

UObject* SingletonCache::cached(std::wstring_view class_name) const
{
    const auto it = m_slots.find(class_name);
    return it == m_slots.end() ? nullptr : it->second.cached();
}

} // namespace gsscoop::game
