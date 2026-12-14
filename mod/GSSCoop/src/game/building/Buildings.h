#pragma once
// Building levels and the tech tree in this machine's game (docs/systems/building.md). Game thread only.
#include "core/sync/PurchaseRefusal.h"
#include "game/mirror/MirrorTargets.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class ArrayLayout;

// An FName array property as strings; empty if the object or property is missing.
std::vector<std::string> name_array(RC::Unreal::UObject* obj, const ArrayLayout& names);
std::string object_name(RC::Unreal::UObject* obj);

class Buildings
{
  public:
    void reset() { m_singletons.clear(); }

    RC::Unreal::UObject* game_state(double now);
    RC::Unreal::UObject* singleton(const wchar_t* class_name, double now) { return m_singletons.find(class_name, now); }
    // The live actors in AGSSGameState.Buildings.
    std::vector<RC::Unreal::UObject*> all(double now);

    static std::optional<std::int32_t> level(RC::Unreal::UObject* building);
    // InteractableActor:SetActorLevel. from_save takes the save-load path (no cutscene or quest events).
    static bool set_level(RC::Unreal::UObject* building, std::int32_t level, bool from_save);

    // Host: pays for a tech tree node with the game's own check and raises its building one level.
    // Returns an empty string when done, else why not, with the reason for the buyer in `refusal`.
    std::string upgrade(RC::Unreal::UObject* technology, double now, core::Refusal& refusal);
    // The building a tech tree node raises, and the level it raises it to.
    RC::Unreal::UObject* building_of(RC::Unreal::UObject* technology, double now);
    static std::optional<std::int32_t> target_level(RC::Unreal::UObject* technology);

    // Closes the PC screen (WBP_MainPC) if it is open, as the game does after a tech tree purchase so the
    // cutscene shows. A client's purchase happens on the host, so the client's game never does it itself.
    static bool close_pc_screen();
    // The open WBP_MainPC, and the HUD that holds it.
    static RC::Unreal::UObject* open_pc_screen(RC::Unreal::UObject** hud = nullptr);

  private:
    SingletonCache m_singletons;
};

} // namespace gsscoop::game
