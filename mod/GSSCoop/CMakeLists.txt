# GSSCoop UE4SS C++ mod. Built from the root CMakeLists (needs the UE4SS target).
# Sources are listed explicitly; keep the layering from docs/CONVENTIONS.md (game -> net -> core).
set(TARGET GSSCoop)

add_library(${TARGET} SHARED
    src/dllmain.cpp

    src/core/Bytes.cpp
    src/core/BytePattern.cpp
    src/core/DumpText.cpp
    src/core/ExportText.cpp
    src/core/Faults.cpp
    src/core/GameBuild.cpp
    src/core/HookTable.cpp
    src/core/TickProfile.cpp
    src/core/PerfWindow.cpp
    src/core/Layout.cpp
    src/core/LogCategories.cpp
    src/core/LossModel.cpp
    src/core/Rotation.cpp
    src/core/ScreenLayout.cpp
    src/core/Sweep.cpp
    src/core/TextSizeCache.cpp
    src/core/UiState.cpp

    src/core/protocol/Decode.cpp
    src/core/protocol/Message.cpp
    src/core/protocol/PosePacking.cpp
    src/core/protocol/Protocol.cpp
    src/core/protocol/SessionCodec.cpp

    src/core/session/Actions.cpp
    src/core/session/CoopWorld.cpp
    src/core/session/FetchTimers.cpp
    src/core/session/IntroState.cpp
    src/core/session/MsgNames.cpp
    src/core/session/NetStats.cpp
    src/core/session/NetWindow.cpp
    src/core/session/Outbox.cpp
    src/core/session/PlayerRecord.cpp
    src/core/session/PoseStream.cpp
    src/core/session/RejoinRetry.cpp
    src/core/session/RejoinTable.cpp
    src/core/session/RejoinTicket.cpp
    src/core/session/RoomCode.cpp
    src/core/session/SaveFollowUp.cpp
    src/core/session/Session.cpp
    src/core/session/SessionHandshake.cpp
    src/core/session/SessionSend.cpp
    src/core/session/SessionWorld.cpp
    src/core/session/WorldTransfer.cpp

    src/core/sync/Achievements.cpp
    src/core/sync/Authority.cpp
    src/core/sync/BankLoanSync.cpp
    src/core/sync/BeltStall.cpp
    src/core/sync/BinSync.cpp
    src/core/sync/BuildingSync.cpp
    src/core/sync/ChallengeSync.cpp
    src/core/sync/ChartAdds.cpp
    src/core/sync/CapsuleOverlap.cpp
    src/core/sync/CardShopSync.cpp
    src/core/sync/CarJumps.cpp
    src/core/sync/CarWashSync.cpp
    src/core/sync/ChatSync.cpp
    src/core/sync/ChartSync.cpp
    src/core/sync/CheckoutFeed.cpp
    src/core/sync/CheckoutView.cpp
    src/core/sync/ClockSync.cpp
    src/core/sync/CustomerHit.cpp
    src/core/sync/CollectibleSync.cpp
    src/core/sync/CustomerRoster.cpp
    src/core/sync/CustomerTasks.cpp
    src/core/sync/DecalDesignSync.cpp
    src/core/sync/DecorationSync.cpp
    src/core/sync/DennisSync.cpp
    src/core/sync/ElvisSync.cpp
    src/core/sync/DeliveryStatus.cpp
    src/core/sync/DriveOwner.cpp
    src/core/sync/EngineState.cpp
    src/core/sync/DeliverySync.cpp
    src/core/sync/EntityTable.cpp
    src/core/sync/EventSync.cpp
    src/core/sync/FieldSync.cpp
    src/core/sync/FuelPriceSync.cpp
    src/core/sync/FuelOrderSync.cpp
    src/core/sync/FuelTankSync.cpp
    src/core/sync/FuelTipSync.cpp
    src/core/sync/GarageCredits.cpp
    src/core/sync/GarageSync.cpp
    src/core/sync/LiftRestore.cpp
    src/core/sync/GarbageOrder.cpp
    src/core/sync/PaintingOrder.cpp
    src/core/sync/HammerEditSync.cpp
    src/core/sync/Interpolator.cpp
    src/core/sync/ItemMotion.cpp
    src/core/sync/ItemTable.cpp
    src/core/sync/KeyBuySync.cpp
    src/core/sync/KeyPickupSync.cpp
    src/core/sync/LevelSet.cpp
    src/core/sync/LitterPushes.cpp
    src/core/sync/LitterSync.cpp
    src/core/sync/LoanBikerSync.cpp
    src/core/sync/LoanSync.cpp
    src/core/sync/LockTable.cpp
    src/core/sync/MailListSync.cpp
    src/core/sync/MailSync.cpp
    src/core/sync/MapPurchase.cpp
    src/core/sync/MoneySync.cpp
    src/core/sync/NozzleTable.cpp
    src/core/sync/PlacementSync.cpp
    src/core/sync/PlaceStride.cpp
    src/core/sync/PlayerDecalSync.cpp
    src/core/sync/PlayerStyles.cpp
    src/core/sync/PurchaseRefusal.cpp
    src/core/sync/PuppetLookPick.cpp
    src/core/sync/QuestSync.cpp
    src/core/sync/RegisterTotalsSync.cpp
    src/core/sync/RepairFeed.cpp
    src/core/sync/RegisterWearSync.cpp
    src/core/sync/SeatedPoses.cpp
    src/core/sync/ServeClaims.cpp
    src/core/sync/SettleBlend.cpp
    src/core/sync/StateDigest.cpp
    src/core/sync/NativeStatWatch.cpp
    src/core/sync/StatCreditBook.cpp
    src/core/sync/StatsSync.cpp
    src/core/sync/StockReplica.cpp
    src/core/sync/StockSync.cpp
    src/core/sync/StorySync.cpp
    src/core/sync/StreamSettle.cpp
    src/core/sync/TankerHoseSync.cpp
    src/core/sync/ThiefSync.cpp
    src/core/sync/ToggleSync.cpp
    src/core/sync/LotterySync.cpp
    src/core/sync/PopularitySync.cpp
    src/core/sync/RideSeats.cpp
    src/core/sync/BodyAnimPick.cpp
    src/core/sync/Gestures.cpp
    src/core/sync/Markers.cpp
    src/core/sync/ToolHold.cpp
    src/core/sync/ToolMenu.cpp
    src/core/sync/ToolSync.cpp
    src/core/sync/TrunkSync.cpp
    src/core/sync/UnlockSync.cpp
    src/core/sync/VehicleCall.cpp
    src/core/sync/VehicleFuelSync.cpp
    src/core/sync/VehicleStates.cpp
    src/core/sync/WallPaintSync.cpp
    src/core/sync/WallSwapSync.cpp
    src/core/sync/WashMeasure.cpp
    src/core/sync/WashPistolSync.cpp
    src/core/sync/WheelSpin.cpp
    src/core/sync/WorkerEnergy.cpp
    src/core/sync/WorkerPairing.cpp
    src/core/sync/WorkerPlanRules.cpp
    src/core/sync/WorkerRoster.cpp

    src/core/tools/ClockJump.cpp
    src/core/tools/Pins.cpp
    src/core/tools/ToolLog.cpp
    src/core/tools/ToolPresets.cpp
    src/core/tools/ToolRows.cpp
    src/core/tools/UnlockPresets.cpp

    src/core/update/Inflate.cpp
    src/core/update/Json.cpp
    src/core/update/ReleaseList.cpp
    src/core/update/SemVer.cpp
    src/core/update/UpdatePlan.cpp
    src/core/update/UpdateStatus.cpp
    src/core/update/VersionAdvice.cpp
    src/core/update/ZipReader.cpp

    src/net/EnetThread.cpp
    src/net/EnetTransport.cpp
    src/net/LossyTransport.cpp
    src/net/MultiTransport.cpp
    src/net/SteamLobby.cpp
    src/net/SteamTransport.cpp

    src/platform/Config.cpp
    src/platform/KeyBinds.cpp
    src/platform/KeyNames.cpp
    src/platform/LogFiles.cpp
    src/platform/PlayerFiles.cpp
    src/platform/SaveBackups.cpp
    src/platform/SaveGuard.cpp
    src/platform/WorldFolders.cpp
    src/platform/WorldSave.cpp

    src/platform/steam/SteamApi.cpp
    src/platform/steam/SteamCallbacks.cpp
    src/platform/steam/SteamNetworking.cpp

    src/platform/update/Https.cpp
    src/platform/update/Sha256.cpp
    src/platform/update/UpdateFiles.cpp
    src/platform/update/Updater.cpp

    src/game/CoopCommands.cpp
    src/game/CoopController.cpp
    src/game/CoopDebug.cpp
    src/game/CoopEvents.cpp
    src/game/CoopJoin.cpp
    src/game/CoopMenu.cpp
    src/game/CoopRejoin.cpp
    src/game/CoopServe.cpp
    src/game/CoopTools.cpp
    src/game/CoopUi.cpp
    src/game/CoopUpdate.cpp
    src/game/CoopWorldHost.cpp
    src/game/PlayerActions.cpp
    src/game/SyncSystems.cpp
    src/game/SyncSystemsList.cpp
    src/game/SyncSystemsPlayers.cpp

    src/game/building/BuildingBuy.cpp
    src/game/building/BuildingDecorations.cpp
    src/game/building/BuildingFollow.cpp
    src/game/building/Buildings.cpp
    src/game/building/BuildingShare.cpp
    src/game/building/CashDeskStyle.cpp
    src/game/building/DecalDesignShare.cpp
    src/game/building/HammerEdits.cpp
    src/game/building/Decorations.cpp
    src/game/building/LevelStreams.cpp
    src/game/building/MapPurchases.cpp
    src/game/building/MapUnlocks.cpp
    src/game/building/PlacementClient.cpp
    src/game/building/PlacementReceive.cpp
    src/game/building/Placements.cpp
    src/game/building/PlacementShare.cpp
    src/game/building/PlayerDecalReceive.cpp
    src/game/building/PlayerDecals.cpp
    src/game/building/PlayerDecalShare.cpp
    src/game/building/PurchaseEvents.cpp
    src/game/building/QueueArrows.cpp
    src/game/building/QueuePointShare.cpp
    src/game/building/RegisterStyleShare.cpp
    src/game/building/RoofFloorShare.cpp
    src/game/building/StationPower.cpp
    src/game/building/ToggleHost.cpp
    src/game/building/ToggleShare.cpp
    src/game/building/ToggleTable.cpp
    src/game/building/WallLayout.cpp
    src/game/building/WallPaintReceive.cpp
    src/game/building/WallPaintShare.cpp
    src/game/building/WallParts.cpp
    src/game/building/WallReplace.cpp
    src/game/building/Walls.cpp
    src/game/building/WallSwapShare.cpp

    src/game/customers/CarControls.cpp
    src/game/customers/ClientAuthority.cpp
    src/game/customers/CustomerActors.cpp
    src/game/customers/CustomerHits.cpp
    src/game/customers/CustomerMoods.cpp
    src/game/customers/CustomerShare.cpp
    src/game/customers/CustomerShareHost.cpp
    src/game/customers/CustomerTaskRead.cpp
    src/game/customers/LevelTrunks.cpp
    src/game/customers/QueueNotifications.cpp
    src/game/customers/TrunkContents.cpp
    src/game/customers/TrunkShare.cpp
    src/game/customers/TrunkShareHost.cpp
    src/game/customers/VehicleStateShare.cpp
    src/game/customers/WorkerFreeze.cpp
    src/game/customers/WorkerPlanApply.cpp
    src/game/customers/WorkerPlanHost.cpp
    src/game/customers/WorkerPlanRead.cpp
    src/game/customers/WorkerPlans.cpp
    src/game/customers/WorkerRead.cpp
    src/game/customers/WorkerShare.cpp
    src/game/customers/WorkerShareClient.cpp
    src/game/customers/WorkerStats.cpp
    src/game/customers/WorkerWidgets.cpp

    src/game/customers/replicas/ActorPose.cpp
    src/game/customers/replicas/CarPaint.cpp
    src/game/customers/replicas/CarReplicas.cpp
    src/game/customers/replicas/CustomerAnimState.cpp
    src/game/customers/replicas/CustomerReplicas.cpp
    src/game/customers/replicas/WalkerReplicas.cpp

    src/game/economy/BankLoanShare.cpp
    src/game/economy/ChartForwarding.cpp
    src/game/economy/ChartShare.cpp
    src/game/economy/ClockShare.cpp
    src/game/economy/EconomyChart.cpp
    src/game/economy/LevelUpCutscene.cpp
    src/game/economy/LoanBikerShare.cpp
    src/game/economy/LoanCalls.cpp
    src/game/economy/LoanShare.cpp
    src/game/economy/MoneyPopups.cpp
    src/game/economy/MoneyShare.cpp
    src/game/economy/PlayerStats.cpp
    src/game/economy/PopularityShare.cpp
    src/game/economy/StatCredit.cpp
    src/game/economy/StationCounters.cpp
    src/game/economy/StatsReceive.cpp
    src/game/economy/StatsShare.cpp
    src/game/economy/Wallet.cpp

    src/game/engine/ActorRead.cpp
    src/game/engine/AssetLoads.cpp
    src/game/engine/Broadcast.cpp
    src/game/engine/CachedObject.cpp
    src/game/engine/EntityRegistry.cpp
    src/game/engine/EntityResolve.cpp
    src/game/engine/EntityScan.cpp
    src/game/engine/FunctionCall.cpp
    src/game/engine/HookAttach.cpp
    src/game/engine/HookCall.cpp
    src/game/engine/HookProbe.cpp
    src/game/engine/HookRegistry.cpp
    src/game/engine/HookTiming.cpp
    src/game/engine/Log.cpp
    src/game/engine/MaterialOverrides.cpp
    src/game/engine/ObjectLookup.cpp
    src/game/engine/Prop.cpp
    src/game/engine/PropertyText.cpp
    src/game/engine/ReplicaSpawn.cpp
    src/game/engine/ScriptDump.cpp

    src/game/events/DennisActors.cpp
    src/game/events/DennisBomb.cpp
    src/game/events/DennisClient.cpp
    src/game/events/DennisShare.cpp
    src/game/events/ElvisShare.cpp
    src/game/events/EventShare.cpp
    src/game/events/GameEvents.cpp
    src/game/events/ThiefShare.cpp

    src/game/items/CardShop.cpp
    src/game/items/CollectiblePickup.cpp
    src/game/items/CollectibleShare.cpp
    src/game/items/HeldItems.cpp
    src/game/items/ItemActors.cpp
    src/game/items/ItemReceive.cpp
    src/game/items/ItemReplicas.cpp
    src/game/items/ItemReport.cpp
    src/game/items/ItemShare.cpp
    src/game/items/RemovedCards.cpp
    src/game/items/ToolBodyAnim.cpp
    src/game/items/ToolCarry.cpp
    src/game/items/ToolCopies.cpp
    src/game/items/ToolHand.cpp
    src/game/items/ToolMeshes.cpp
    src/game/items/ToolPartPool.cpp

    src/game/maintenance/BinReceive.cpp
    src/game/maintenance/BinShare.cpp
    src/game/maintenance/BrushWashHook.cpp
    src/game/maintenance/CarWashStrokes.cpp
    src/game/maintenance/CarWashClient.cpp
    src/game/maintenance/CarWashHost.cpp
    src/game/maintenance/CarWashLayout.cpp
    src/game/maintenance/CarWashMesh.cpp
    src/game/maintenance/CarWashParts.cpp
    src/game/maintenance/CarWashShare.cpp
    src/game/maintenance/CashWear.cpp
    src/game/maintenance/GarageClient.cpp
    src/game/maintenance/GarageHost.cpp
    src/game/maintenance/GarageParts.cpp
    src/game/maintenance/GarageShare.cpp
    src/game/maintenance/GarbageOrders.cpp
    src/game/maintenance/PaintingOrders.cpp
    src/game/maintenance/LiftScreens.cpp
    src/game/maintenance/Graffiti.cpp
    src/game/maintenance/LitterActors.cpp
    src/game/maintenance/LitterPush.cpp
    src/game/maintenance/LitterReceive.cpp
    src/game/maintenance/LitterShare.cpp
    src/game/maintenance/RegisterWearShare.cpp
    src/game/maintenance/RestoredLifts.cpp
    src/game/maintenance/RepairCopies.cpp
    src/game/maintenance/RepairReads.cpp
    src/game/maintenance/RepairStats.cpp
    src/game/maintenance/RepairWatch.cpp
    src/game/maintenance/ScratchDecals.cpp
    src/game/maintenance/TrashBins.cpp
    src/game/maintenance/WashPistolParts.cpp
    src/game/maintenance/WashPistolRead.cpp
    src/game/maintenance/WashPistolShare.cpp

    src/game/mirror/CallForward.cpp
    src/game/mirror/FieldMirror.cpp
    src/game/mirror/MirrorTables.cpp
    src/game/mirror/MirrorTargets.cpp

    src/game/players/BodyAnims.cpp
    src/game/players/GestureShare.cpp
    src/game/players/LocalPlayer.cpp
    src/game/players/LookTrace.cpp
    src/game/players/MarkerShare.cpp
    src/game/players/PuppetCollision.cpp
    src/game/players/PuppetGestures.cpp
    src/game/players/PuppetLayout.cpp
    src/game/players/PuppetLooks.cpp
    src/game/players/PuppetManager.cpp
    src/game/players/PuppetSeat.cpp
    src/game/players/PuppetSpawn.cpp
    src/game/players/PuppetTint.cpp
    src/game/players/PuppetWalk.cpp
    src/game/players/Riding.cpp
    src/game/players/StyleShare.cpp

    src/game/quests/ChallengeShare.cpp
    src/game/quests/Challenges.cpp
    src/game/quests/KeyBuyShare.cpp
    src/game/quests/KeyItemGrant.cpp
    src/game/quests/KeyPickupShare.cpp
    src/game/quests/LocalAchievements.cpp
    src/game/quests/Mail.cpp
    src/game/quests/MailShare.cpp
    src/game/quests/NewItemPopup.cpp
    src/game/quests/QuestShare.cpp
    src/game/quests/Quests.cpp
    src/game/quests/TutorialObjectives.cpp
    src/game/quests/UnlockShare.cpp
    src/game/quests/UnlockTags.cpp

    src/game/session/ClientSaves.cpp
    src/game/session/CoopWorldList.cpp
    src/game/session/CoopWorldSaves.cpp
    src/game/session/CoopWorlds.cpp
    src/game/session/DesyncCheck.cpp
    src/game/session/IntroWatch.cpp
    src/game/session/NetStack.cpp
    src/game/session/PlayerRecordFiles.cpp
    src/game/session/PlayerRecords.cpp
    src/game/session/PlayerRestore.cpp
    src/game/session/SaveShare.cpp
    src/game/session/SaveLoad.cpp
    src/game/session/SaveSlotList.cpp
    src/game/session/WorldJoin.cpp
    src/game/session/WorldJoinLoad.cpp

    src/game/shop/FuelOrderForward.cpp
    src/game/shop/FuelPriceShare.cpp
    src/game/shop/FuelTank.cpp
    src/game/shop/FuelTankShare.cpp
    src/game/shop/FuelTips.cpp
    src/game/shop/FuelValve.cpp
    src/game/shop/LotteryMachine.cpp
    src/game/shop/LotteryShare.cpp
    src/game/shop/NozzleShare.cpp
    src/game/shop/ShelfReads.cpp
    src/game/shop/ShelfShare.cpp
    src/game/shop/StationLocks.cpp
    src/game/shop/TankerHose.cpp
    src/game/shop/TankerHoseClient.cpp
    src/game/shop/TankerMarkers.cpp
    src/game/shop/WarehouseShare.cpp

    src/game/shop/checkout/BeltClear.cpp
    src/game/shop/checkout/BeltCopies.cpp
    src/game/shop/checkout/BeltMotion.cpp
    src/game/shop/checkout/CashRegister.cpp
    src/game/shop/checkout/CashTotals.cpp
    src/game/shop/checkout/CheckoutLayout.cpp
    src/game/shop/checkout/CheckoutClient.cpp
    src/game/shop/checkout/CheckoutHost.cpp
    src/game/shop/checkout/CheckoutWatch.cpp
    src/game/shop/checkout/FuelClient.cpp
    src/game/shop/checkout/FuelClientHooks.cpp
    src/game/shop/checkout/RegisterTotalsShare.cpp
    src/game/shop/checkout/RemoteCheckout.cpp
    src/game/shop/checkout/StagedCustomer.cpp
    src/game/shop/checkout/StationQueue.cpp
    src/game/shop/checkout/StationUse.cpp
    src/game/shop/checkout/WatchReads.cpp

    src/game/shop/delivery/ComingVehicles.cpp
    src/game/shop/delivery/DeliveryReplicas.cpp
    src/game/shop/delivery/DeliveryQueue.cpp
    src/game/shop/delivery/DeliveryShare.cpp
    src/game/shop/delivery/DeliveryStatusShow.cpp
    src/game/shop/delivery/OrderForward.cpp
    src/game/shop/delivery/OrderProbe.cpp
    src/game/shop/delivery/PalletCarry.cpp
    src/game/shop/delivery/TruckParts.cpp

    src/game/story/PhoneCalls.cpp
    src/game/story/PrologueScene.cpp
    src/game/story/StoryShare.cpp
    src/game/story/VipMarker.cpp

    src/game/tools/BuildingRaise.cpp
    src/game/tools/BuildingTools.cpp
    src/game/tools/CarWashTools.cpp
    src/game/tools/ChallengeTools.cpp
    src/game/tools/LotteryTools.cpp
    src/game/tools/CheatTools.cpp
    src/game/tools/CustomerTools.cpp
    src/game/tools/EconomyTools.cpp
    src/game/tools/EventTools.cpp
    src/game/tools/FeatureTools.cpp
    src/game/tools/GarageTools.cpp
    src/game/tools/HostTools.cpp
    src/game/tools/KeyItemTools.cpp
    src/game/tools/LiftCustomer.cpp
    src/game/tools/MailTools.cpp
    src/game/tools/MaintenanceTools.cpp
    src/game/tools/ProductTools.cpp
    src/game/tools/SaveTools.cpp
    src/game/tools/WorkerTools.cpp
    src/game/tools/WorldTools.cpp

    src/game/ui/CoopKeys.cpp
    src/game/ui/CoopPanel.cpp
    src/game/ui/CoopPanelDetails.cpp
    src/game/ui/HostToolsPanel.cpp
    src/game/ui/HostToolsSide.cpp
    src/game/ui/HostToolsStyle.cpp
    src/game/ui/KeysMenu.cpp
    src/game/ui/LookMenu.cpp
    src/game/ui/MainMenuBuild.cpp
    src/game/ui/MainMenuButtons.cpp
    src/game/ui/MainMenuGameStart.cpp
    src/game/ui/MenuPanels.cpp
    src/game/ui/MenuStyle.cpp
    src/game/ui/MenuStyleParts.cpp
    src/game/ui/MenuWidgetText.cpp
    src/game/ui/MenuWidgets.cpp
    src/game/ui/PauseGuard.cpp
    src/game/ui/SessionUi.cpp
    src/game/ui/VersionLabel.cpp
    src/game/ui/WorldsMenu.cpp
    src/game/ui/WorldsMenuBuild.cpp

    src/game/ui/chat/ChatBox.cpp
    src/game/ui/chat/ChatShare.cpp

    src/game/ui/hud/ChatPanel.cpp
    src/game/ui/hud/HudCanvas.cpp
    src/game/ui/hud/HudIcons.cpp
    src/game/ui/hud/MarkerTags.cpp
    src/game/ui/hud/HudStyle.cpp
    src/game/ui/hud/NameTags.cpp
    src/game/ui/hud/Overlay.cpp
    src/game/ui/hud/PlayerList.cpp
    src/game/ui/hud/ScreenEdge.cpp
    src/game/ui/hud/SideNotifications.cpp
    src/game/ui/hud/StatusBar.cpp
    src/game/ui/hud/ToastStack.cpp

    src/game/vehicles/DuneShare.cpp
    src/game/vehicles/EngineLooks.cpp
    src/game/vehicles/PlayerVehicles.cpp
    src/game/vehicles/RideShare.cpp
    src/game/vehicles/VehicleEffects.cpp
    src/game/vehicles/VehicleFuelShare.cpp
    src/game/vehicles/VehicleShare.cpp
    src/game/vehicles/VehicleShown.cpp
    src/game/vehicles/WheelAnim.cpp
)

# The same sources as a second target with its own object files. build.ps1 -Fast compiles it
# without optimization, which takes about half as long; releases are always GSSCoop.
get_target_property(_coop_sources ${TARGET} SOURCES)
add_library(${TARGET}Fast SHARED EXCLUDE_FROM_ALL ${_coop_sources})

foreach(_coop_target ${TARGET} ${TARGET}Fast)
    # The Message variant's code needs more sections than an object file holds by default.
    target_compile_options(${_coop_target} PRIVATE /bigobj)
    target_include_directories(${_coop_target} PRIVATE
        src
        "${PROJECT_SOURCE_DIR}/external/enet/include"
    )
    target_link_libraries(${_coop_target} PUBLIC UE4SS PRIVATE GSSCommon enet winhttp bcrypt)
    # Store only the PDB's file name in the DLL, not the folder it was built in.
    target_link_options(${_coop_target} PRIVATE "/PDBALTPATH:%_PDB%")

    # UObject.hpp costs seconds per file, so precompile it with the headers nearly every file uses.
    # Protocol.h stays out: only the few files that need the whole Message variant include it.
    # The test build compiles core/ without UE4SS, so a core file that leans on a UE4SS header from
    # here still fails there.
    target_precompile_headers(${_coop_target} PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/core/session/Session.h"
        <Unreal/UObject.hpp>
        <Unreal/UObjectGlobals.hpp>
        <Unreal/FWeakObjectPtr.hpp>
        <Unreal/CoreUObject/UObject/Class.hpp>
        <Unreal/NameTypes.hpp>
        <algorithm>
        <cstdint>
        <format>
        <map>
        <optional>
        <set>
        <string>
        <string_view>
        <utility>
        <vector>
    )
endforeach()

# platform/ sets its own Windows macros, so it skips the precompiled header.
list(FILTER _coop_sources INCLUDE REGEX "^src/platform/")
set_source_files_properties(${_coop_sources} PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
