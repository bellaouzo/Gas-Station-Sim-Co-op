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
