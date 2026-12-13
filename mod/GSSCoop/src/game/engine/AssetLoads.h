#pragma once
// Loading assets the game hasn't loaded. A blocking load stalls the frame for as long as the disk and
// any background loads queued before it take, so replicas and tool copies start their loads in the
// background and spawn once they are done. Game thread only.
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

// Starts loading an asset in the background the first time it is asked about. True once it is in memory
// and finished loading, and also once the wait passes a few seconds, or when a background load can't be
// started: the caller then loads it blocking.
bool asset_ready(RC::Unreal::UWorld* world, const std::string& path, double now, bool as_class);

// The same for things that can wait to show (tool copies): a background load still running after the wait
// is asked for again instead of finished on the game thread. Only an asset that can't load in the
// background at all is left to a blocking load.
bool asset_ready_waiting(RC::Unreal::UWorld* world, const std::string& path, double now, bool as_class);

inline bool class_ready(RC::Unreal::UWorld* world, const std::string& path, double now)
{
    return asset_ready(world, path, now, true);
}

// Before a map load.
void clear_asset_loads();

} // namespace gsscoop::game
