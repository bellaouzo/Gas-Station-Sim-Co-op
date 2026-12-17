#include "EntityScan.h"

#include "ObjectLookup.h"

#include <algorithm>
#include <cstddef>
#include <Unreal/AActor.hpp>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UnrealInitializer.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{

using namespace RC::Unreal;

bool usable_actor(UObject* obj)
{
    return obj && !obj->IsUnreachable() && !obj->HasAnyInternalFlags(EInternalObjectFlags::PendingKill) &&
           !obj->HasAnyFlags(RF_ClassDefaultObject) && !obj->HasAnyFlags(RF_ArchetypeObject) && obj->IsA<AActor>();
}

// FindAllOf for several class names at once. Through the engine's hash tables each FindAllOf is cheap,
// far cheaper than one walk over every object, so those stay. Without the tables every FindAllOf walks
// all objects; then the names share one walk that matches the way FindAllOf does.
std::vector<std::vector<UObject*>> find_all_of_each(const std::vector<std::wstring>& names)
{
    std::vector<std::vector<UObject*>> found(names.size());
    if (names.empty())
    {
        return found;
    }
    if (UnrealInitializer::ShouldUseHashTables())
    {
        for (std::size_t i = 0; i < names.size(); ++i)
        {
            find_all_of(names[i], found[i]);
        }
        return found;
    }
    std::vector<FName> fnames;
    for (const auto& name : names)
    {
        fnames.emplace_back(name);
    }
    std::vector<char> hit(names.size());
    UObjectGlobals::ForEachUObject([&](UObject* obj, int32, int32) {
        UClass* cls = obj ? obj->GetClassPrivate() : nullptr;
        if (!cls)
        {
            return RC::LoopAction::Continue;
        }
        std::fill(hit.begin(), hit.end(), 0);
        bool any = false;
        for (UStruct* s = cls; s; s = s->GetSuperStruct())
        {
            for (std::size_t i = 0; i < fnames.size(); ++i)
            {
                if (!hit[i] && s->GetNamePrivate().Equals(fnames[i]))
                {
                    hit[i] = 1;
                    any = true;
                }
            }
        }
        if (any && UObjectGlobals::IsValidObjectForFindXOf(obj))
        {
            for (std::size_t i = 0; i < hit.size(); ++i)
            {
                if (hit[i])
                {
                    found[i].push_back(obj);
                }
            }
        }
        return RC::LoopAction::Continue;
    });
    return found;
}

} // namespace gsscoop::game
