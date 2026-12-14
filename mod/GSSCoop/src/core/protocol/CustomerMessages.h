#pragma once
// Customer messages (docs/protocol.md, "Customers"); part of the Message variant in Protocol.h.
#include "Checks.h"
#include "core/Bytes.h"
#include "core/Types.h"
#include "MaterialParams.h"
#include "MsgType.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

namespace gsscoop::core
{

inline constexpr std::uint8_t k_max_vehicle_setup = 3;
inline constexpr std::uint8_t k_vehicle_setup_repair = 2; // EVehicleOptymalizeType::Repair

// A customer the host spawned, with its car if it came in one. Classes are class paths, e.g.
// "/Game/.../Customer_NBM_FE_16.Customer_NBM_FE_16_C".
struct CustomerSpawnMsg
{
    static constexpr MsgType k_type = MsgType::CustomerSpawn;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId id{k_no_entity};
    NetId vehicle{k_no_entity}; // k_no_entity = walked in, or the car is already gone
    std::string character_class;
    std::string vehicle_class;
    Vec3 pos;
    Rot3 rot;
    Vec3 vehicle_pos;
    Rot3 vehicle_rot;
    std::vector<PaintColor> paint_colors; // empty when there is no car
    std::vector<PaintScalar> paint_scalars;
    // The car's AGSSWheeledVehicle.VehicleOptymalizeType (0 default, 1 fuel, 2 repair, 3 car wash). Its
    // BeginPlay keeps only the parts that job needs, so a pump customer's car has a fuel cap.
    std::uint8_t vehicle_setup{};

    static constexpr auto k_fields = std::tuple{&CustomerSpawnMsg::id,
                                                &CustomerSpawnMsg::vehicle,
                                                &CustomerSpawnMsg::character_class,
                                                &CustomerSpawnMsg::vehicle_class,
                                                &CustomerSpawnMsg::pos,
                                                &CustomerSpawnMsg::rot,
                                                &CustomerSpawnMsg::vehicle_pos,
                                                &CustomerSpawnMsg::vehicle_rot,
                                                &CustomerSpawnMsg::paint_colors,
                                                &CustomerSpawnMsg::paint_scalars,
                                                &CustomerSpawnMsg::vehicle_setup};
    bool valid() const
    {
        return id != k_no_entity && id != vehicle && !character_class.empty() &&
               (vehicle == k_no_entity) == vehicle_class.empty() && vehicle_setup <= k_max_vehicle_setup &&
               plausible_pos(pos) && finite_rot(rot) && plausible_pos(vehicle_pos) && finite_rot(vehicle_rot);
    }
};

// A customer or a customer's car no longer exists on the host.
struct CustomerGoneMsg
{
    static constexpr MsgType k_type = MsgType::CustomerGone;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId id{k_no_entity};

    static constexpr auto k_fields = std::tuple{&CustomerGoneMsg::id};
    bool valid() const { return id != k_no_entity; }
};

inline constexpr std::uint8_t k_pose_hidden = 1;     // the host hides the actor
inline constexpr std::uint8_t k_pose_in_vehicle = 2; // the customer is attached to its car (seated)
// The body animation Blueprint's car state, set when the car-entry montage starts and held while driving.
inline constexpr std::uint8_t k_pose_anim_vehicle = 4;
inline constexpr std::uint8_t k_pose_anim_ground = 8;
inline constexpr std::uint8_t k_pose_anim_entered = 16;
inline constexpr std::uint8_t k_pose_anim_flags = k_pose_anim_vehicle | k_pose_anim_ground | k_pose_anim_entered;
// AAICharacterBase.MovementType (EMovementType: 0 walking, 1 vehicle, 2 flying) in bits 5-6. The body
// animation copies it from the pawn every update, so it decides between standing and sitting.
inline constexpr std::uint8_t k_pose_movement_shift = 5;
inline constexpr std::uint8_t k_pose_movement_mask = 0x60;
inline constexpr std::uint8_t k_pose_flags = 0x7F;

// Packed on the wire (PosePacking.cpp): the position in quarter centimetres, the angles in 65536ths of
// a turn, pitch and roll only when the actor is tilted.
struct AiPose
{
    NetId id{k_no_entity};
    Vec3 pos;
    Rot3 rot;
    std::uint8_t flags{};

    void pack(ByteWriter& w) const;
    bool unpack(ByteReader& r);
    bool valid() const { return id != k_no_entity && plausible_pos(pos); }
};

enum class CustomerAnimKind : std::uint8_t
{
    Action = 1, // OnStartActionAnim: paying, thanking, angry, ...
    Dialog = 2, // OnStartDialogAnim: talking head
};

// A one-off animation the host's customer started; the client plays the same on its replica.
struct CustomerAnimMsg
{
    static constexpr MsgType k_type = MsgType::CustomerAnim;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId id{k_no_entity};
    CustomerAnimKind kind{CustomerAnimKind::Action};
    std::int32_t anim{};

    static constexpr auto k_fields = std::tuple{&CustomerAnimMsg::id, &CustomerAnimMsg::kind, &CustomerAnimMsg::anim};
    bool valid() const
    {
        return id != k_no_entity && (kind == CustomerAnimKind::Action || kind == CustomerAnimKind::Dialog);
    }
};

inline constexpr std::size_t k_max_mood_reason = 64;

// The happy or angry face over the host's customer (TestScalingWidget_C:UpdateHappy, its own call).
struct CustomerMoodMsg
{
    static constexpr MsgType k_type = MsgType::CustomerMood;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId id{k_no_entity};
    std::int32_t count{};
    std::int32_t min{};
    std::int32_t max{};
    bool happy{};
    std::int32_t level{};
    std::string reason;

    static constexpr auto k_fields =
        std::tuple{&CustomerMoodMsg::id,    &CustomerMoodMsg::count, &CustomerMoodMsg::min,   &CustomerMoodMsg::max,
                   &CustomerMoodMsg::happy, &CustomerMoodMsg::level, &CustomerMoodMsg::reason};
    bool valid() const { return id != k_no_entity && reason.size() <= k_max_mood_reason; }
};

// A montage the host's customer started (getting in or out of a car, paying, ...).
struct CustomerMontageMsg
{
    static constexpr MsgType k_type = MsgType::CustomerMontage;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId id{k_no_entity};
    std::string mesh;    // the skeletal mesh component's object name on the customer
    std::string montage; // object path of the UAnimMontage
    float rate{1.f};
    float start{};

    static constexpr auto k_fields =
        std::tuple{&CustomerMontageMsg::id, &CustomerMontageMsg::mesh, &CustomerMontageMsg::montage,
                   &CustomerMontageMsg::rate, &CustomerMontageMsg::start};
    bool valid() const { return id != k_no_entity && !mesh.empty() && !montage.empty(); }
};

inline constexpr std::uint8_t k_task_result_max = 2;
inline constexpr float k_max_fuel_amount = 100000.f;

// What a host customer is doing: its current task, the station it targets and who serves it.
// Sent when any of these change and to joining players.
struct CustomerTaskMsg
{
    static constexpr MsgType k_type = MsgType::CustomerTask;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId id{k_no_entity};
    std::string task;                // task class name, e.g. "GoToCash_C"
    NetId target{k_no_entity};       // the register, pump or shelf it targets, if that is an entity
    PlayerId assistant{k_no_player}; // the player serving it
    std::uint8_t result{};           // ETaskResult of the task: 0 success, 1 failed, 2 ignore
    float fuel{};                    // AAICharacterBase.FuelAmount: what it wants at a pump
    bool arrived{};                  // in line at its register or pump, where the game counts it on the HUD

    static constexpr auto k_fields = std::tuple{
        &CustomerTaskMsg::id,     &CustomerTaskMsg::task, &CustomerTaskMsg::target, &CustomerTaskMsg::assistant,
        &CustomerTaskMsg::result, &CustomerTaskMsg::fuel, &CustomerTaskMsg::arrived};
    bool valid() const
    {
        return id != k_no_entity && !task.empty() && result <= k_task_result_max && std::isfinite(fuel) &&
               fuel >= 0.f && fuel <= k_max_fuel_amount;
    }
};

struct BasketItem
{
    std::string item_class; // class path of the product
    std::int32_t amount{};  // > 0

    static constexpr auto k_fields = std::tuple{&BasketItem::item_class, &BasketItem::amount};
    bool valid() const { return !item_class.empty() && amount > 0; }
};

// Host: what a customer put on a register's counter, for a client that may serve it.
struct CheckoutBasketMsg
{
    static constexpr MsgType k_type = MsgType::CheckoutBasket;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId station{k_no_entity};
    NetId customer{k_no_entity};
    std::vector<BasketItem> items;

    static constexpr auto k_fields =
        std::tuple{&CheckoutBasketMsg::station, &CheckoutBasketMsg::customer, &CheckoutBasketMsg::items};
    bool valid() const { return station != k_no_entity && customer != k_no_entity; }
};

inline constexpr float k_max_checkout_money = 100000.f;

// Client: how its checkout of a host customer ended. The host pays and finishes the customer.
struct CheckoutResultMsg
{
    static constexpr MsgType k_type = MsgType::CheckoutResult;
    static constexpr Direction k_dir = Direction::ToHost;
    NetId station{k_no_entity};
    NetId customer{k_no_entity};
    std::uint8_t result{}; // ETaskResult
    float money{};         // what the game would have paid, tip included
    float spent_fuel{};    // litres pumped; 0 for a register

    static constexpr auto k_fields =
        std::tuple{&CheckoutResultMsg::station, &CheckoutResultMsg::customer, &CheckoutResultMsg::result,
                   &CheckoutResultMsg::money, &CheckoutResultMsg::spent_fuel};
    bool valid() const
    {
        return station != k_no_entity && customer != k_no_entity && result <= k_task_result_max &&
               std::isfinite(money) && money >= 0.f && money <= k_max_checkout_money && plausible_litres(spent_fuel);
    }
};

inline constexpr std::uint8_t k_vehicle_parked = 1; // VehicleInteractMode: doors, fuel cap and hood usable
inline constexpr std::uint8_t k_vehicle_lamps = 2;
inline constexpr std::uint8_t k_vehicle_alarm = 4;
inline constexpr std::uint8_t k_vehicle_hood_open = 8;
inline constexpr std::uint8_t k_vehicle_flags = 15;

// What the host's car shows: parked, lamps, alarm and hood, as k_vehicle_* bits. Vehicle is the car's id
// from CustomerSpawn. Sent on every change and to joiners.
struct VehicleStateMsg
{
    static constexpr MsgType k_type = MsgType::VehicleState;
    static constexpr Direction k_dir = Direction::ToClient;
    NetId vehicle{k_no_entity};
    std::uint8_t flags{};

    static constexpr auto k_fields = std::tuple{&VehicleStateMsg::vehicle, &VehicleStateMsg::flags};
    bool valid() const { return vehicle != k_no_entity && flags <= k_vehicle_flags; }
};

// Where the host's customers and their cars are, sent with the player transforms.
struct AiTransformsMsg
{
    static constexpr MsgType k_type = MsgType::AiTransforms;
    static constexpr Direction k_dir = Direction::ToClient;
    std::uint32_t seq{};
    double time{}; // host clock, seconds
    std::vector<AiPose> poses;

    static constexpr auto k_fields = std::tuple{&AiTransformsMsg::seq, &AiTransformsMsg::time, &AiTransformsMsg::poses};
    bool valid() const { return plausible_time(time); }
};

// Keeps each packet under ENet's fragment size (about 1364 bytes at the default MTU): a larger unreliable
// packet is sent as reliable fragments, and Steam drops a whole message when one fragment is lost.
inline constexpr std::size_t k_max_poses_per_packet = 40;

// Cars the host's game moved further at once than they could drive (a stuck car put back on its road),
// with their pose after the jump. Seq and time are those of the AiTransforms that carries the same pose.
// Reliable, so a lost pose packet can't turn the jump into a slide on the client.
struct AiSnapMsg
{
    static constexpr MsgType k_type = MsgType::AiSnap;
    static constexpr Direction k_dir = Direction::ToClient;
    std::uint32_t seq{};
    double time{};
    std::vector<AiPose> poses;

    static constexpr auto k_fields = std::tuple{&AiSnapMsg::seq, &AiSnapMsg::time, &AiSnapMsg::poses};
    bool valid() const { return plausible_time(time) && !poses.empty() && poses.size() <= k_max_poses_per_packet; }
};

// Splits msg into parts of at most k_max_poses_per_packet poses with the same seq and time.
std::vector<AiTransformsMsg> split_transforms(const AiTransformsMsg& msg);
std::vector<AiSnapMsg> split_snaps(const AiSnapMsg& msg);

} // namespace gsscoop::core
