#pragma once
// Reads and writes on product actors for item sync (docs/systems/interaction.md). Game thread only.
#include "core/Types.h"

#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace RC::Unreal
{
class UObject;
class UClass;
} // namespace RC::Unreal

namespace gsscoop::game
{

class ItemActors
{
  public:
    // A shop product (AGasStationProduct) or trash (ATrashItemBase), full bags included. Tools, pallets
    // and the rest of AItem are left alone.
    bool is_shared(RC::Unreal::UObject* obj);
    // The pawn's AGSSCharacterBase.HandleActor if it is a shared product.
    RC::Unreal::UObject* in_hand(RC::Unreal::UObject* pawn);

  private:
    RC::Unreal::UClass* m_product{};
    RC::Unreal::UClass* m_trash{};
    bool m_looked_up{};
};

// The fields this file reads; false and one error line if the game's differ.
bool check_item_layout(std::string_view system);
// The pawn's HandleActor, whatever it holds; none if the pawn has no such field.
std::optional<RC::Unreal::UObject*> held_actor(RC::Unreal::UObject* pawn);

// Where the copy is and what it shows, for the log: position, root, mesh, visibility, physics.
std::string describe_item(RC::Unreal::UObject* item);

// Not null, not being destroyed and not hidden. A product put on a shelf is destroyed (hypothesis: or hidden).
bool item_exists(RC::Unreal::UObject* item);
core::Pose item_pose(RC::Unreal::UObject* item);

// remote: another player moves it, so physics and collision are off and it follows their stream.
// Otherwise it lies still for anyone to pick up: collision on, physics left off.
void set_remote_controlled(RC::Unreal::UObject* item, bool remote);
// Physics and collision on, so it falls by itself (an item a leaving player held).
void let_fall(RC::Unreal::UObject* item);
// Takes the item out of the local player's hands without throwing it: clears the handle and detaches it.
void drop_from_hand(RC::Unreal::UObject* pawn, RC::Unreal::UObject* item);

// The nearest live product of exactly item_class within tolerance of origin that skip doesn't reject.
// Items attached to something (a shelf display, a hand) are skipped.
RC::Unreal::UObject* find_loose(const std::string& item_class, const core::Vec3& origin, float tolerance,
                                const std::function<bool(RC::Unreal::UObject*)>& skip);

} // namespace gsscoop::game
