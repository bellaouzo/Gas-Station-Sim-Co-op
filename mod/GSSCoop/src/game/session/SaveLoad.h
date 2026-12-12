#pragma once
// Loading a save slot without the main menu, the way F9 does: InitLoadGame and the loading screen, then
// OpenLevel (F9's handler opens the level itself 3 s later). Game thread only.
#include <optional>
#include <string_view>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

// GSSGameInstance:InitLoadGame(slot), then GSSGameInstance_BP_C:ShowLoadScreen(true, None).
bool begin_save_load(std::string_view slot);
// GameplayStatics:OpenLevel(level), not absolute, like Continue and F9. The load starts on a later frame.
bool open_level(RC::Unreal::UObject* context, std::string_view level);
// GSSGameInstance.bIsGameLoading, if it can be read.
std::optional<bool> game_instance_loading();

} // namespace gsscoop::game
