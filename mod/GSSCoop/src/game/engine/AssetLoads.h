#pragma once
// Loading assets the game hasn't loaded. A blocking load stalls the frame for as long as the disk and
// any background loads queued before it take, so replicas start their class loading in the background
// and spawn once it is done. Game thread only.
#include <string>
#include <string_view>

namespace RC::Unreal
{
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

// Loads on the game thread (LoadAsset_Blocking, or LoadClassAsset_Blocking for a class). A path that
// failed once returns null without trying again until clear_asset_loads. Slow loads are logged.
RC::Unreal::UObject* load_blocking(const std::string& path, bool as_class);

// Starts loading a class in the background the first time it is asked about. True once the class is in
// memory and finished loading, and also once the wait passes a few seconds, or when a background load
// can't be started: the caller then loads it blocking, as before.
bool class_ready(RC::Unreal::UWorld* world, const std::string& path, double now);

// Before a map load.
void clear_asset_loads();

} // namespace gsscoop::game
