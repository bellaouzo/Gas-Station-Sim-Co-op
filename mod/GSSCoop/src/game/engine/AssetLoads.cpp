#include "AssetLoads.h"

#include "common/Platform.h"
#include "FunctionCall.h"
#include "Log.h"
#include "ObjectLookup.h"
#include "RawTypes.h"

#include <cstdint>
#include <format>
#include <map>
#include <set>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <Unreal/World.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr double k_slow_load = 0.01;
// A background load that isn't done by then is finished with a blocking one.
constexpr double k_wait_limit = 5.0;
// LatentInfo UUIDs for the world's latent actions; far from the small numbers Blueprints use.
constexpr std::int32_t k_first_uuid = 0x47530000;

// FLatentActionInfo. Linkage -1 and no function: nothing is called when the load is done.
struct RawLatentInfo
{
    std::int32_t linkage{-1};
    std::int32_t uuid{};
    std::uint32_t function_index{};
    std::uint32_t function_number{};
    UObject* target{};
};
static_assert(sizeof(RawLatentInfo) == 24);

struct Background
{
    double since{};
    bool started{};
};

std::set<std::string> g_failed;
std::map<std::string, Background> g_background;
std::int32_t g_next_uuid = k_first_uuid;
bool g_background_logged{};

UObject* kismet()
{
    return find_object_as<UObject>(STR("/Script/Engine.Default__KismetSystemLibrary"));
}

// A class whose package is still being loaded exists before it is usable.
bool done_loading(UObject* obj)
{
    constexpr auto k_loading = static_cast<EObjectFlags>(RF_NeedLoad | RF_NeedPostLoad);
    for (UObject* o : {obj, obj ? obj->GetOutermost() : nullptr})
    {
        if (!o || o->HasAnyFlags(k_loading) || o->HasAnyInternalFlags(EInternalObjectFlags::AsyncLoading))
        {
            return false;
        }
    }
    return true;
}

// LoadClassAsset is a latent Blueprint node. The world holds the action, and the action holds the
// load's handle until the class is in.
bool start_background(UWorld* world, const std::string& path)
{
    FunctionCall load(kismet(), STR("LoadClassAsset"));
    RawLatentInfo latent;
    latent.uuid = g_next_uuid++;
    latent.target = world;
    const bool ok = world && load.set<UObject*>("WorldContextObject", world) &&
                    load.set<RawSoftPtr>("AssetClass", soft_ptr(widen(path))) &&
                    load.set<RawLatentInfo>("LatentInfo", latent) && load.invoke();
    if (!ok && !std::exchange(g_background_logged, true))
    {
        log_warn("perf", "can't load classes in the background (KismetSystemLibrary:LoadClassAsset); replicas "
                         "load theirs on the game thread");
    }
    return ok;
}

} // namespace

UObject* load_blocking(const std::string& path, bool as_class)
{
    if (g_failed.contains(path))
    {
        return nullptr;
    }
    const double start = platform::now_seconds();
    FunctionCall load(kismet(), as_class ? STR("LoadClassAsset_Blocking") : STR("LoadAsset_Blocking"));
    UObject* obj = nullptr;
    if (load.set<RawSoftPtr>(as_class ? "AssetClass" : "Asset", soft_ptr(widen(path))) && load.invoke())
    {
        obj = load.get<UObject*>("ReturnValue").value_or(nullptr);
    }
    if (const double took = platform::now_seconds() - start; took >= k_slow_load)
    {
        log_info("perf", std::format("loading {} held the game for {:.0f} ms", path, took * 1000.0));
    }
    if (!obj)
    {
        g_failed.insert(path);
    }
    return obj;
}

bool class_ready(UWorld* world, const std::string& path, double now)
{
    UObject* cls = find_object(path);
    if (cls && done_loading(cls))
    {
        g_background.erase(path);
        return true;
    }
    if (g_failed.contains(path))
    {
        return true;
    }
    auto [it, added] = g_background.try_emplace(path, Background{now, false});
    if (added)
    {
        it->second.started = start_background(world, path);
    }
    return !it->second.started || now - it->second.since >= k_wait_limit;
}

void clear_asset_loads()
{
    g_failed.clear();
    g_background.clear();
}

} // namespace gsscoop::game
