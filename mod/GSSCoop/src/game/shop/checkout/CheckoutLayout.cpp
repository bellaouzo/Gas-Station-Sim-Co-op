#include "CheckoutLayout.h"

namespace gsscoop::game::cash
{

namespace
{

constexpr std::size_t k_product_size = 0x10;
constexpr std::size_t k_waypoint_size = 0x10;

} // namespace

const ArrayLayout k_products_to_scan{
    L"ProductsToScan",
    k_product_size,
    {{L"ProductClass", 0x0, 8}, {L"ItemAmount", 0x8, 4}, {L"ItemsScannedSuccessfully", 0xC, 4}}};
const ArrayLayout k_products_on_belt{L"ProductsOnBelt", k_product_size};
const ArrayLayout k_products_scanned{L"ProductsAlreadyScanned", k_product_size};
const Prop<RawArray> k_products_in_bag{L"ProductsInBag"};
const ArrayLayout k_spawned_actors{L"SpawnedActors", sizeof(void*)};
const Prop<bool> k_minigame_active{L"bMinigameActive"};
const Prop<bool> k_timer_started{L"bTimerStarted"};
const Prop<bool> k_customer_waiting{L"bCustomerWaitingToBeServed"};
const Prop<std::int32_t> k_minigame_products{L"CurrentMinigameProducts"};
const Prop<std::int32_t> k_minigame_scanned{L"CurrentMinigameScannedProducts"};
const Prop<std::int32_t> k_minigame_failed{L"CurrentMinigameFailedProducts"};
const ObjectProp k_cash_basket{L"CashBasket"};
const ObjectProp k_started_character{L"StartedMiniGameCharacter"};
const ArrayLayout k_waypoints{L"Waypoints", k_waypoint_size, {{L"AICharacterBase", 0x0, 8}}};

const ObjectProp k_current_task{L"CurrentActiveTask"};
const ObjectProp k_target_actor{L"TargetActor"};
const ObjectProp k_task_customer{L"AICharacterBase"};
const ObjectProp k_owner_character{L"OwnerCharacter"};
const ObjectProp k_item_inventory{L"ItemInventory"};

const LayoutTable k_register_layout{
    "register checkout",
    {
        {L"/Script/GSS2.CashShop",
         {&k_products_to_scan, &k_products_on_belt, &k_products_scanned, &k_products_in_bag, &k_spawned_actors,
          &k_minigame_active, &k_timer_started, &k_customer_waiting, &k_minigame_products, &k_minigame_scanned,
          &k_minigame_failed, &k_cash_basket, &k_waypoints}},
        {L"/Game/Blueprints/Buildings/CashShop_BP.CashShop_BP_C", {&k_started_character}},
        {L"/Script/GSS2.AICharacterBase", {&k_current_task, &k_target_actor, &k_item_inventory}},
        {L"/Script/GSS2.TaskBase", {&k_task_customer}},
        {L"/Script/GSS2.Item", {&k_owner_character}},
    }};

const LayoutTable k_pump_layout{"pump checkout",
                                {
                                    {L"/Script/GSS2.FuelStation", {&k_waypoints}},
                                    {L"/Script/GSS2.AICharacterBase", {&k_current_task, &k_target_actor}},
                                    {L"/Script/GSS2.TaskBase", {&k_task_customer}},
                                }};

} // namespace gsscoop::game::cash
