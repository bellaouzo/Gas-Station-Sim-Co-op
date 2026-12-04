#include "MirrorTargets.h"

#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

int g_replay_depth = 0;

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
