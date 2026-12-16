#include "ObjectLookup.h"

#include "common/Platform.h"
#include "Log.h"
#include "Prop.h"

#include <algorithm>
#include <functional>
#include <string>
#include <unordered_map>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/FWeakObjectPtr.hpp>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UnrealInitializer.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectArray.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <Unreal/UObjectHashTables.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// A class found by name is kept this long, in case another class of the same name loads; one that wasn't
// found is looked for again sooner.
constexpr double k_keep_found = 5.0;
constexpr double k_keep_missing = 1.0;

struct Roots
{
    std::vector<FWeakObjectPtr> classes;
    double until{};
};

std::unordered_map<std::wstring, Roots, WideNameHash, std::equal_to<>> g_roots;

bool hash_tables()
{
    return UnrealInitializer::ShouldUseHashTables();
}

// The objects of a class and its subclasses, read under the table lock and checked after it, the way
// UE4SS's own hash searcher does. fn returns true to stop; so does this.
template <class Fn> bool for_each_of_class(UClass* cls, Fn&& fn)
{
    std::vector<FUObjectItem*> items;
    {
        const auto& tables = FUObjectHashTables::Get();
        FUObjectHashTables::FScopedLock lock(tables);
        tables.ForEachObjectOfClassIncludingDerived(cls, [&](UObjectBase* obj) {
            if (obj)
            {
                items.push_back(static_cast<UObject*>(obj)->GetObjectItem());
            }
        });
    }
    for (FUObjectItem* item : items)
    {
        UObject* obj = item ? item->GetUObject() : nullptr;
        if (obj && !item->IsUnreachable() && fn(obj))
        {
            return true;
        }
    }
    return false;
}

// Classes with this short name, minus any that another one already covers as its parent. The name hash
// holds only the objects with this name's hash, so this doesn't walk every class.
std::vector<FWeakObjectPtr> root_classes(const FName& name)
{
    std::vector<FUObjectItem*> items;
    {
        const auto& tables = FUObjectHashTables::Get();
        FUObjectHashTables::FScopedLock lock(tables);
        tables.ForEachObjectWithNameHash(GetObjectHash(name), [&](UObjectBase* obj) {
            if (obj)
            {
                items.push_back(static_cast<UObject*>(obj)->GetObjectItem());
            }
        });
    }
    std::vector<UClass*> matches;
    for (FUObjectItem* item : items)
    {
        UObject* obj = item ? item->GetUObject() : nullptr;
        if (obj && !item->IsUnreachable() && obj->GetNamePrivate().Equals(name) && obj->IsA(UClass::StaticClass()))
        {
            matches.push_back(static_cast<UClass*>(obj));
        }
    }
    std::vector<FWeakObjectPtr> roots;
    for (UClass* candidate : matches)
    {
        bool covered = false;
        for (UClass* other : matches)
        {
            covered = covered || (other != candidate && candidate->IsChildOf(other));
        }
        if (!covered)
        {
            roots.emplace_back(candidate);
        }
    }
    return roots;
}

const std::vector<FWeakObjectPtr>& cached_roots(std::wstring_view class_name)
{
    const double now = platform::now_seconds();
    auto it = g_roots.find(class_name);
    if (it == g_roots.end())
    {
        it = g_roots.emplace(std::wstring(class_name), Roots{}).first;
    }
    Roots& entry = it->second;
    bool stale = now >= entry.until;
    for (const auto& weak : entry.classes)
    {
        stale = stale || !weak.Get();
    }
    if (stale)
    {
        const FName name(std::wstring(class_name).c_str(), FNAME_Find);
        entry.classes = name == FName() ? std::vector<FWeakObjectPtr>{} : root_classes(name);
        entry.until = now + (entry.classes.empty() ? k_keep_missing : k_keep_found);
    }
    return entry.classes;
}

// right after a map change the old world's object can still be listed first
bool usable_first(UObject* obj)
{
    return !obj->IsUnreachable() && !obj->HasAnyInternalFlags(EInternalObjectFlags::PendingKill);
}

} // namespace

UObject* find_object(std::wstring_view path)
{
    const std::wstring text(path);
    if (text.empty())
    {
        return nullptr;
    }
    if (hash_tables() && text.front() == L'/')
    {
        return FUObjectHashTables::StaticFindObjectByPath(nullptr, text.c_str(), false, true);
    }
    return UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr, text);
}

UObject* find_object(std::string_view path)
{
    return find_object(std::wstring_view(widen(path)));
}

UObject* find_child(UObject* outer, std::wstring_view name)
{
    const std::wstring text(name);
    if (!outer || text.empty())
    {
        return nullptr;
    }
    if (!hash_tables())
    {
        return UObjectGlobals::StaticFindObject<UObject*>(nullptr, outer, text);
    }
    const FName fname(text.c_str(), FNAME_Find);
    return fname == FName() ? nullptr : FUObjectHashTables::Get().StaticFindObjectFast(nullptr, outer, fname, false);
}

void find_all_of(std::wstring_view class_name, std::vector<UObject*>& out)
{
    if (!hash_tables())
    {
        UObjectGlobals::FindAllOf(std::wstring(class_name), out);
        return;
    }
    for (const auto& weak : cached_roots(class_name))
    {
        if (auto* cls = static_cast<UClass*>(weak.Get()))
        {
            for_each_of_class(cls, [&](UObject* obj) {
                if (UObjectGlobals::IsValidObjectForFindXOf(obj))
                {
                    out.push_back(obj);
                }
                return false;
            });
        }
    }
}

UObject* find_first_of(std::wstring_view class_name)
{
    if (!hash_tables())
    {
        std::vector<UObject*> found;
        find_all_of(class_name, found);
        const auto it = std::find_if(found.begin(), found.end(), usable_first);
        return it == found.end() ? nullptr : *it;
    }
    UObject* first = nullptr;
    for (const auto& weak : cached_roots(class_name))
    {
        auto* cls = static_cast<UClass*>(weak.Get());
        if (cls && for_each_of_class(cls, [&](UObject* obj) {
                if (UObjectGlobals::IsValidObjectForFindXOf(obj) && usable_first(obj))
                {
                    first = obj;
                }
                return first != nullptr;
            }))
        {
            break;
        }
    }
    return first;
}

void clear_lookup_cache()
{
    g_roots.clear();
}

} // namespace gsscoop::game
