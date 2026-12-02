#include "HudIcons.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"

#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

#include <format>
#include <system_error>

namespace gsscoop::game
{
namespace
{

using RC::Unreal::UObject;

UObject* import_texture(UObject* library, UObject* world_context, const std::filesystem::path& file)
{
    std::error_code ec;
    if (!std::filesystem::exists(file, ec))
    {
        return nullptr;
    }
    FunctionCall call(library, STR("ImportFileAsTexture2D"));
    if (!call.set<UObject*>("WorldContextObject", world_context) || !call.set_string("Filename", file.wstring()) ||
        !call.invoke())
    {
        return nullptr;
    }
    UObject* texture = call.get<UObject*>("ReturnValue").value_or(nullptr);
    if (texture)
    {
        texture->SetRootSet();  // kept for the whole run, across map loads
    }
    return texture;
}

} // namespace

void HudIcons::load(UObject* world_context)
{
    if (std::exchange(m_tried, true))
    {
        return;
    }
    UObject* library = RC::Unreal::UObjectGlobals::StaticFindObject<UObject*>(
        nullptr, nullptr, STR("/Script/Engine.Default__KismetRenderingLibrary"));
    int loaded = 0;
    const auto load_one = [&](RC::Unreal::FWeakObjectPtr& slot, const char* name) {
        if (UObject* texture = library ? import_texture(library, world_context, m_dir / name) : nullptr)
        {
            slot = RC::Unreal::FWeakObjectPtr(texture);
            ++loaded;
        }
    };
    load_one(m_players[0], "icon_players_32.png");
    load_one(m_players[1], "icon_players_64.png");
    load_one(m_host[0], "icon_host_32.png");
    load_one(m_host[1], "icon_host_64.png");
    if (loaded == 4)
    {
        log_info("ui", "HUD icons loaded");
    }
    else
    {
        log_warn("ui", std::format("only {} of 4 HUD icons loaded from '{}'; the HUD draws without the rest", loaded,
                                   m_dir.string()));
    }
}

UObject* HudIcons::pick(const RC::Unreal::FWeakObjectPtr (&icons)[2], float ui)
{
    UObject* big = icons[1].Get();
    UObject* small = icons[0].Get();
    return ui > 1.2f && big ? big : small ? small : big;
}

} // namespace gsscoop::game
