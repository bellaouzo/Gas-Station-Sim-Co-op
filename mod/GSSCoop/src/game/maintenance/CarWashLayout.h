#pragma once
// The car wash fields read and written in place: the pump (ACarWash), a station, its pistol and nozzles,
// and a car's washable mesh. Game thread only.
#include "game/engine/Prop.h"

#include <cstdint>

namespace gsscoop::game::wash
{

struct RawLinearColor
{
    float r, g, b, a;
};

extern const Prop<float> k_pressure;
extern const Prop<float> k_max_pressure;
extern const Prop<float> k_used;
extern const Prop<float> k_loss;
extern const Prop<RC::Unreal::UObject*> k_vehicle;
extern const Prop<bool> k_automatic;
extern const Prop<float> k_target;
extern const Prop<bool> k_picked;
extern const Prop<RC::Unreal::UObject*> k_mid;
extern const Prop<std::int32_t> k_main_index;
extern const Prop<RawLinearColor> k_color;
extern const Prop<float> k_coat;
extern const Prop<RC::Unreal::UObject*> k_wash_mid;
extern const Prop<RawArray> k_nozzles;
extern const Prop<std::int32_t> k_nozzle_index;
extern const Prop<RC::Unreal::UObject*> k_params;
extern const Prop<float> k_strength;

extern const LayoutTable k_layout;

} // namespace gsscoop::game::wash
