#include "LevelStreams.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"

#include <algorithm>
#include <cctype>
#include <format>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <utility>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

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

// ULevelStreaming
const Prop<bool> k_should_be_loaded{L"bShouldBeLoaded"};
const Prop<bool> k_should_be_visible{L"bShouldBeVisible"};

bool set_flag(UObject* obj, const wchar_t* function, const char* param, bool value)
{
    FunctionCall call(obj, function);
    return call.set<bool>(param, value) && call.invoke();
}

} // namespace

void LevelStreams::reset()
{
    m_levels.clear();
    m_scan.reset();
    m_last_found = 0;
}

void LevelStreams::rescan(double now)
{
    m_scan.wait(now);
    std::vector<UObject*> found;
    find_all_of(STR("LevelStreamingDynamic"), found);
    if (found.size() == m_last_found)
    {
        return; // the same sublevels as last time; a name still missing isn't a streaming level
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
        std::string path = narrow(package->ToString());
        const std::string key = key_of(path);
        if (!key.empty() && key != "none" && !m_levels.contains(key))
        {
            m_levels[key] = Known{FWeakObjectPtr(obj), std::move(path)};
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
        if (UObject* obj = it->second.obj.Get(); usable(obj))
        {
            return obj;
        }
        m_levels.erase(it);
    }
    if (m_scan.waiting(now))
    {
        return nullptr;
    }
    rescan(now);
    it = m_levels.find(key);
    return it != m_levels.end() ? it->second.obj.Get() : nullptr;
}

std::optional<core::StreamState> LevelStreams::state(const std::string& level, double now)
{
    return read_state(find(level, now));
}

std::vector<core::LevelReading> LevelStreams::readings(double now)
{
    // Streaming entries come with the map and don't change, and FindAllOf walks every object, so only the
    // first reading scans; find() rescans for a name it doesn't know.
    if (m_levels.empty() && !m_scan.waiting(now))
    {
        rescan(now);
    }
    std::vector<core::LevelReading> out;
    for (const auto& [key, known] : m_levels)
    {
        UObject* obj = known.obj.Get();
        if (const auto state = usable(obj) ? read_state(obj) : std::nullopt)
        {
            out.push_back(core::LevelReading{known.package, *state});
        }
    }
    return out;
}

std::optional<core::StreamState> LevelStreams::read_state(UObject* obj)
{
    if (!obj)
    {
        return std::nullopt;
    }
    const auto loaded = k_should_be_loaded.get(obj);
    const auto visible = k_should_be_visible.get(obj);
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
