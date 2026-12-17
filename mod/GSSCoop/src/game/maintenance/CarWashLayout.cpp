#include "CarWashLayout.h"

namespace gsscoop::game::wash
{

using RC::Unreal::UObject;

const Prop<float> k_pressure{L"CurrentWaterPressure"};
const Prop<float> k_max_pressure{L"CurrentMaximumWaterPressure"};
const Prop<float> k_used{L"PressureSinceLastSpawn"};
const Prop<float> k_loss{L"PressureLossPerSecond"};
const Prop<UObject*> k_vehicle{L"CurrentVehicle"};
const Prop<bool> k_automatic{L"CarWashIsAutomatic"};
const Prop<float> k_target{L"CarWashPercentTarget"};
const Prop<bool> k_picked{L"bIsPickedUp"};
const Prop<UObject*> k_mid{L"Mid"};
const Prop<std::int32_t> k_main_index{L"MainMaterialIndex"};
const Prop<RawLinearColor> k_color{L"CarColor"};
const Prop<float> k_coat{L"RandomCoatVal"};
const Prop<UObject*> k_wash_mid{L"DynamicMaterialForWashing"};
const Prop<RawArray> k_nozzles{L"ValidNozzles"};
const Prop<std::int32_t> k_nozzle_index{L"NozzleIndex"};
const Prop<UObject*> k_params{L"CarWashParamCollection"};
const Prop<float> k_strength{L"WashingStrength"};
const LayoutTable k_layout{
    "car wash",
    {{L"/Script/GSS2.CarWash", {&k_pressure, &k_max_pressure, &k_used, &k_loss}},
     {L"/Script/GSS2.CarWashStation", {&k_vehicle, &k_automatic}},
     {L"/Script/GSS2.CarWashPistol", {&k_picked, &k_mid, &k_nozzles, &k_nozzle_index, &k_params}},
     {L"/Script/GSS2.NozzleData", {&k_strength}},
     {L"/Script/GSS2.WashableCarMesh", {&k_target, &k_main_index, &k_color, &k_coat, &k_wash_mid}}}};

} // namespace gsscoop::game::wash
