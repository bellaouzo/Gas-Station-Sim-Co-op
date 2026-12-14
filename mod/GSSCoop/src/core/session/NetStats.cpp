#include "NetStats.h"

#include "core/protocol/DigestMessages.h"
#include "core/protocol/WallMessages.h"

#include <algorithm>
#include <format>

namespace gsscoop::core
{
namespace
{

const char* known_name(MsgType type)
{
    switch (type)
    {
    case MsgType::Hello:
        return "Hello";
    case MsgType::Welcome:
        return "Welcome";
    case MsgType::Reject:
        return "Reject";
    case MsgType::PlayerJoined:
        return "PlayerJoined";
    case MsgType::PlayerLeft:
        return "PlayerLeft";
    case MsgType::Goodbye:
        return "Goodbye";
    case MsgType::PlayerTransform:
        return "PlayerTransform";
    case MsgType::EntityBind:
        return "EntityBind";
    case MsgType::EntityGone:
        return "EntityGone";
    case MsgType::EntitiesSynced:
        return "EntitiesSynced";
    case MsgType::EconomyAdd:
        return "EconomyAdd";
    case MsgType::StyleChoice:
        return "StyleChoice";
    case MsgType::PlayerStyles:
        return "PlayerStyles";
    case MsgType::MoneyState:
        return "MoneyState";
    case MsgType::MoneyDelta:
        return "MoneyDelta";
    case MsgType::MoneyPopup:
        return "MoneyPopup";
    case MsgType::TimeSync:
        return "TimeSync";
    case MsgType::ShelfContents:
        return "ShelfContents";
    case MsgType::ShelfStock:
        return "ShelfStock";
    case MsgType::ShelfDelta:
        return "ShelfDelta";
    case MsgType::WarehouseContents:
        return "WarehouseContents";
    case MsgType::WarehouseStock:
        return "WarehouseStock";
    case MsgType::WarehouseDelta:
        return "WarehouseDelta";
    case MsgType::LockClaim:
        return "LockClaim";
    case MsgType::LockRelease:
        return "LockRelease";
    case MsgType::LockState:
        return "LockState";
    case MsgType::NozzlePose:
        return "NozzlePose";
    case MsgType::TankLevel:
        return "TankLevel";
    case MsgType::TankDelta:
        return "TankDelta";
    case MsgType::FuelOrder:
        return "FuelOrder";
    case MsgType::TankerHose:
        return "TankerHose";
    case MsgType::FuelTip:
        return "FuelTip";
    case MsgType::ActionRequest:
        return "ActionRequest";
    case MsgType::ActionResult:
        return "ActionResult";
    case MsgType::ActionApplied:
        return "ActionApplied";
    case MsgType::CustomerSpawn:
        return "CustomerSpawn";
    case MsgType::CustomerGone:
        return "CustomerGone";
    case MsgType::AiTransforms:
        return "AiTransforms";
    case MsgType::AiSnap:
        return "AiSnap";
    case MsgType::CustomerAnim:
        return "CustomerAnim";
    case MsgType::CustomerMontage:
        return "CustomerMontage";
    case MsgType::CustomerTask:
        return "CustomerTask";
    case MsgType::CheckoutBasket:
        return "CheckoutBasket";
    case MsgType::CheckoutResult:
        return "CheckoutResult";
    case MsgType::VehicleState:
        return "VehicleState";
    case MsgType::WorldBegin:
        return "WorldBegin";
    case MsgType::WorldChunk:
        return "WorldChunk";
    case MsgType::WorldAck:
        return "WorldAck";
    case MsgType::FieldValues:
        return "FieldValues";
    case MsgType::ForwardedCall:
        return "ForwardedCall";
    case MsgType::ItemSpawn:
        return "ItemSpawn";
    case MsgType::ItemAnnounce:
        return "ItemAnnounce";
    case MsgType::ItemUpdate:
        return "ItemUpdate";
    case MsgType::ItemState:
        return "ItemState";
    case MsgType::ItemTransforms:
        return "ItemTransforms";
    case MsgType::ItemGone:
        return "ItemGone";
    case MsgType::BuildingLevel:
        return "BuildingLevel";
    case MsgType::MapUnlocked:
        return "MapUnlocked";
    case MsgType::LevelState:
        return "LevelState";
    case MsgType::DecorationsHidden:
        return "DecorationsHidden";
    case MsgType::DeliveryTruck:
        return "DeliveryTruck";
    case MsgType::TruckDoor:
        return "TruckDoor";
    case MsgType::PalletDone:
        return "PalletDone";
    case MsgType::DeliveryOrder:
        return "DeliveryOrder";
    case MsgType::PalletCarry:
        return "PalletCarry";
    case MsgType::DeliveryComing:
        return "DeliveryComing";
    case MsgType::VehiclePose:
        return "VehiclePose";
    case MsgType::DuneStage:
        return "DuneStage";
    case MsgType::VehicleFuel:
        return "VehicleFuel";
    case MsgType::VehicleFuelDelta:
        return "VehicleFuelDelta";
    case MsgType::KeyPickupTaken:
        return "KeyPickupTaken";
    case MsgType::KeyPickups:
        return "KeyPickups";
    case MsgType::KeyItemBought:
        return "KeyItemBought";
    case MsgType::KeyItemsBought:
        return "KeyItemsBought";
    case MsgType::WorldToggles:
        return "WorldToggles";
    case MsgType::LitterSpawn:
        return "LitterSpawn";
    case MsgType::LitterGone:
        return "LitterGone";
    case MsgType::LitterAnnounce:
        return "LitterAnnounce";
    case MsgType::LitterPush:
        return "LitterPush";
    case MsgType::RideSeats:
        return "RideSeats";
    case MsgType::LitterSynced:
        return "LitterSynced";
    case MsgType::GameEvents:
        return "GameEvents";
    case MsgType::RuinState:
        return "RuinState";
    case MsgType::DennisSpawn:
        return "DennisSpawn";
    case MsgType::DennisGone:
        return "DennisGone";
    case MsgType::DennisSound:
        return "DennisSound";
    case MsgType::ElvisSpawn:
        return "ElvisSpawn";
    case MsgType::ElvisGone:
        return "ElvisGone";
    case MsgType::PlayerGesture:
        return "PlayerGesture";
    case MsgType::PlayerMarker:
        return "PlayerMarker";
    case MsgType::MarkerClear:
        return "MarkerClear";
    case MsgType::ChatSay:
        return "ChatSay";
    case MsgType::ChatLine:
        return "ChatLine";
    case MsgType::ChatRefused:
        return "ChatRefused";
    case MsgType::ThiefLoot:
        return "ThiefLoot";
    case MsgType::QuestState:
        return "QuestState";
    case MsgType::QuestReport:
        return "QuestReport";
    case MsgType::ChallengeState:
        return "ChallengeState";
    case MsgType::MailRead:
        return "MailRead";
    case MsgType::MailOpened:
        return "MailOpened";
    case MsgType::MailList:
        return "MailList";
    case MsgType::StationTotals:
        return "StationTotals";
    case MsgType::StationChanges:
        return "StationChanges";
    case MsgType::StatAdded:
        return "StatAdded";
    case MsgType::StatCredit:
        return "StatCredit";
    case MsgType::EconomyDay:
        return "EconomyDay";
    case MsgType::EconomyDayKeys:
        return "EconomyDayKeys";
    case MsgType::RoofLevel:
        return "RoofLevel";
    case MsgType::FloorMaterial:
        return "FloorMaterial";
    case MsgType::QueuePoints:
        return "QueuePoints";
    case MsgType::StateDigest:
        return "StateDigest";
    case MsgType::ResyncRequest:
        return "ResyncRequest";
    case MsgType::LevelSet:
        return "LevelSet";
    case MsgType::TrunkLoot:
        return "TrunkLoot";
    case MsgType::ToolCarry:
        return "ToolCarry";
    case MsgType::ToolPose:
        return "ToolPose";
    case MsgType::CollectiblesTaken:
        return "CollectiblesTaken";
    case MsgType::BinState:
        return "BinState";
    case MsgType::BinFill:
        return "BinFill";
    case MsgType::UnlockTags:
        return "UnlockTags";
    case MsgType::WorkerSpawn:
        return "WorkerSpawn";
    case MsgType::WorkerGone:
        return "WorkerGone";
    case MsgType::WallPaint:
        return "WallPaint";
    case MsgType::WallPainted:
        return "WallPainted";
    case MsgType::WallSwap:
        return "WallSwap";
    case MsgType::PieceSpawn:
        return "PieceSpawn";
    case MsgType::PieceMove:
        return "PieceMove";
    case MsgType::PieceGone:
        return "PieceGone";
    case MsgType::PiecesSynced:
        return "PiecesSynced";
    case MsgType::CheckoutEvent:
        return "CheckoutEvent";
    case MsgType::CheckoutItems:
        return "CheckoutItems";
    case MsgType::FuelProgress:
        return "FuelProgress";
    case MsgType::RepairShape:
        return "RepairShape";
    case MsgType::RepairPoses:
        return "RepairPoses";
    }
    return nullptr;
}

} // namespace

void NetStats::record(std::span<const std::uint8_t> packet, bool in)
{
    if (packet.empty())
    {
        return;
    }
    NetTypeStats& row = m_types[packet[0]];
    (in ? row.in : row.out).add(packet.size());
    (in ? m_in : m_out).add(packet.size());
}

std::vector<NetTypeStats> NetStats::rows() const
{
    std::vector<NetTypeStats> out;
    for (std::size_t i = 0; i < m_types.size(); ++i)
    {
        const NetTypeStats& row = m_types[i];
        if (row.in.packets || row.out.packets)
        {
            out.push_back(row);
            out.back().type = static_cast<std::uint8_t>(i);
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const NetTypeStats& a, const NetTypeStats& b) {
        return a.in.bytes + a.out.bytes > b.in.bytes + b.out.bytes;
    });
    return out;
}

std::string msg_type_name(std::uint8_t type)
{
    if (const char* name = known_name(static_cast<MsgType>(type)))
    {
        return name;
    }
    return std::format("type {}", type);
}

std::string byte_text(std::uint64_t bytes)
{
    if (bytes < 1024)
    {
        return std::format("{} B", bytes);
    }
    if (bytes < 1024 * 1024)
    {
        return std::format("{:.1f} KB", static_cast<double>(bytes) / 1024.0);
    }
    return std::format("{:.1f} MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
}

} // namespace gsscoop::core
