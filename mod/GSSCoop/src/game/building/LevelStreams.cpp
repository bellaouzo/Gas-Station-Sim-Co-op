#include "LevelStreams.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"

#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

#include <algorithm>
#include <cctype>
#include <format>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr double k_scan_interval = 5.0;

std::string key_of(const std::string& level)
{
    std::string key = core::short_level_name(level);
    std::transform(key.begin(), key.end(), key.begin(),
                   [](char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); });
    return key;
}

bool usable(UObject* obj)
{
    return obj && !obj->IsUnreachable() && !obj->HasAnyFlags(RF_ClassDefaultObject) &&
           !obj->HasAnyFlags(RF_ArchetypeObject);
}

std::optional<bool> flag(UObject* obj, const wchar_t* name)
{
    auto* prop = static_cast<FBoolProperty*>(obj->GetPropertyByNameInChain(name));
    return prop ? std::optional<bool>(prop->GetPropertyValueInContainer(obj)) : std::nullopt;
}

bool set_flag(UObject* obj, const wchar_t* function, const char* param, bool value)
{
    FunctionCall call(obj, function);
    return call.set<bool>(param, value) && call.invoke();
}

} // namespace

void LevelStreams::reset()
{
    m_levels.clear();
    m_next_scan = 0.0;
    m_last_found = 0;
}

void LevelStreams::rescan(double now)
{
    m_next_scan = now + k_scan_interval;
    std::vector<UObject*> found;
    UObjectGlobals::FindAllOf(STR("LevelStreamingDynamic"), found);
    if (found.size() == m_last_found)
    {
        return;  // the same sublevels as last time; a name still missing isn't a streaming level
    }
    m_last_found = found.size();
    std::size_t added = 0;
    for (UObject* obj : found)
    {
        if (!usable(obj))
        {
            continue;
        }
        FunctionCall call(obj, STR("GetWorldAssetPackageFName"));
        if (!call.invoke())
        {
            continue;
        }
        const auto package = call.get<FName>("ReturnValue");
        if (!package)
        {
            continue;
        }
        const std::string key = key_of(narrow(package->ToString()));
        if (!key.empty() && key != "none" && !m_levels.contains(key))
        {
            m_levels[key] = FWeakObjectPtr(obj);
            ++added;
        }
    }
    if (added > 0)
    {
        log_verbose("building", std::format("found {} streaming sublevel(s), {} known", added, m_levels.size()));
    }
}

UObject* LevelStreams::find(const std::string& level, double now)
{
    const std::string key = key_of(level);
    auto it = m_levels.find(key);
    if (it != m_levels.end())
    {
        if (UObject* obj = it->second.Get(); usable(obj))
        {
            return obj;
        }
        m_levels.erase(it);
    }
    if (now < m_next_scan)
    {
        return nullptr;
    }
    rescan(now);
    it = m_levels.find(key);
    return it != m_levels.end() ? it->second.Get() : nullptr;
}

std::optional<core::StreamState> LevelStreams::state(const std::string& level, double now)
{
    UObject* obj = find(level, now);
    if (!obj)
    {
        return std::nullopt;
    }
    const auto loaded = flag(obj, STR("bShouldBeLoaded"));
    const auto visible = flag(obj, STR("bShouldBeVisible"));
    if (!loaded || !visible)
    {
        return std::nullopt;
    }
    return core::StreamState{*loaded, *loaded && *visible};
}

bool LevelStreams::apply(const std::string& level, core::StreamState state, double now)
{
    UObject* obj = find(level, now);
    if (!obj)
    {
        return false;
    }
    if (state.loaded)
    {
        return set_flag(obj, STR("SetShouldBeLoaded"), "bInShouldBeLoaded", true) &&
               set_flag(obj, STR("SetShouldBeVisible"), "bInShouldBeVisible", state.visible);
    }
    return set_flag(obj, STR("SetShouldBeVisible"), "bInShouldBeVisible", false) &&
           set_flag(obj, STR("SetShouldBeLoaded"), "bInShouldBeLoaded", false);
}

} // namespace gsscoop::game
