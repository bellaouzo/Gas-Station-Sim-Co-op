# Off-game unit tests for every mod's pure code (no UE4SS). Build+run: .\scripts\build.ps1 -Tests
#   GSSCoop: core/ + net/ (ENet loopback, Steam faked) + platform/   GSSTracer: TraceFilter, TraceText
cmake_minimum_required(VERSION 3.22)
project(GSSCoopTests LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")
set(COOP_SRC "${REPO_ROOT}/mod/GSSCoop/src")
set(TRACER_SRC "${REPO_ROOT}/mod/GSSTracer/src")
add_subdirectory("${REPO_ROOT}/external/enet" "${CMAKE_BINARY_DIR}/enet" EXCLUDE_FROM_ALL)

add_executable(GSSCoopTests
    TestMain.cpp
    test_bytes.cpp
    test_protocol.cpp
    test_protocol_fuzz.cpp
    test_fields.cpp
    test_interpolator.cpp
    test_settle_blend.cpp
    test_session.cpp
    test_rejoin.cpp
    test_goodbye.cpp
    test_handshake.cpp
    test_uistate.cpp
    test_enet.cpp
    test_tracefilter.cpp
    test_tracetext.cpp
    test_hooktable.cpp
    test_authority.cpp
    test_entity.cpp
    test_money.cpp
    test_clock.cpp
    test_stock.cpp
    test_locks.cpp
    test_saveguard.cpp
    test_actions.cpp
    test_customers.cpp
    test_pose_packing.cpp
    test_steam_transport.cpp
    test_steam_lobby.cpp
    test_multitransport.cpp
    test_world.cpp
    test_intro.cpp
    test_config.cpp
    test_mirror.cpp
    test_logfiles.cpp
    test_serve.cpp
    test_items.cpp
    test_tools.cpp
    test_nozzle.cpp
    test_vehicles.cpp
    test_wheel_spin.cpp
    test_checkout_watch.cpp
    test_belt_stall.cpp
    test_building.cpp
    test_decorations.cpp
    test_fuel_price.cpp
    test_fuel_tank.cpp
    test_fuel_order.cpp
    test_puppet_looks.cpp
    test_router.cpp
    test_stock_replica.cpp
    test_echo_guard.cpp
    test_id_index.cpp
    test_delivery.cpp
    test_delivery_status.cpp
    test_vehicle_call.cpp
    test_tanker_hose.cpp
    test_vehicle_states.cpp
    test_toggles.cpp
    test_lottery.cpp
    test_popularity.cpp
    test_quest.cpp
    test_story.cpp
    test_challenge_sync.cpp
    test_bins.cpp
    test_register_totals.cpp
    test_repair_feed.cpp
    test_register_wear.cpp
    test_litter.cpp
    test_events.cpp
    test_every.cpp
    test_faults.cpp
    test_tick_profile.cpp
    test_perf_window.cpp
    test_dennis.cpp
    test_map_purchase.cpp
    test_garbage_order.cpp
    test_purchase_refusal.cpp
    test_placing.cpp
    test_rotation.cpp
    test_trunk.cpp
    test_tool_rows.cpp
    test_tool_log.cpp
    test_tool_presets.cpp
    test_save_backups.cpp
    test_save_follow_up.cpp
    test_wall_paint.cpp
    test_wall_swap.cpp
    test_mail.cpp
    test_layout.cpp
    test_logging.cpp
    test_state_digest.cpp
    test_stats.cpp
    test_chart_sync.cpp
    test_stat_credit.cpp
    test_garage_credits.cpp
    test_lift_restore.cpp
    test_car_wash.cpp
    test_wash_pistol.cpp
    test_unlocks.cpp
    test_stream_settle.cpp
    test_worker_energy.cpp
    test_worker_plans.cpp
    test_workers.cpp
    test_lossy_model.cpp
    test_lossy_session.cpp
    test_lossy_transport.cpp
    test_garage.cpp
    test_loan.cpp
    test_bank_loan.cpp
    test_vehicle_fuel.cpp
    test_key_buy.cpp
    test_key_pickup.cpp
    "${COOP_SRC}/core/Bytes.cpp"
    "${COOP_SRC}/core/DumpText.cpp"
    "${COOP_SRC}/core/Faults.cpp"
    "${COOP_SRC}/core/HookTable.cpp"
    "${COOP_SRC}/core/TickProfile.cpp"
    "${COOP_SRC}/core/PerfWindow.cpp"
    "${COOP_SRC}/core/Layout.cpp"
    "${COOP_SRC}/core/LogCategories.cpp"
    "${COOP_SRC}/core/LossModel.cpp"
    "${COOP_SRC}/core/Rotation.cpp"
    "${COOP_SRC}/core/UiState.cpp"
    "${COOP_SRC}/core/protocol/Decode.cpp"
    "${COOP_SRC}/core/protocol/Message.cpp"
    "${COOP_SRC}/core/protocol/PosePacking.cpp"
    "${COOP_SRC}/core/protocol/Protocol.cpp"
    "${COOP_SRC}/core/protocol/SessionCodec.cpp"
    "${COOP_SRC}/core/session/Actions.cpp"
    "${COOP_SRC}/core/session/IntroState.cpp"
    "${COOP_SRC}/core/session/NetStats.cpp"
    "${COOP_SRC}/core/session/Outbox.cpp"
    "${COOP_SRC}/core/session/RejoinRetry.cpp"
    "${COOP_SRC}/core/session/RejoinTable.cpp"
    "${COOP_SRC}/core/session/RejoinTicket.cpp"
    "${COOP_SRC}/core/session/RoomCode.cpp"
    "${COOP_SRC}/core/session/SaveFollowUp.cpp"
    "${COOP_SRC}/core/session/Session.cpp"
    "${COOP_SRC}/core/session/SessionHandshake.cpp"
    "${COOP_SRC}/core/session/SessionWorld.cpp"
    "${COOP_SRC}/core/session/WorldTransfer.cpp"
    "${COOP_SRC}/core/sync/Authority.cpp"
    "${COOP_SRC}/core/sync/BankLoanSync.cpp"
    "${COOP_SRC}/core/sync/BeltStall.cpp"
    "${COOP_SRC}/core/sync/BuildingSync.cpp"
    "${COOP_SRC}/core/sync/CarWashSync.cpp"
    "${COOP_SRC}/core/sync/ChartSync.cpp"
    "${COOP_SRC}/core/sync/CheckoutFeed.cpp"
    "${COOP_SRC}/core/sync/CheckoutView.cpp"
    "${COOP_SRC}/core/sync/ClockSync.cpp"
    "${COOP_SRC}/core/sync/BinSync.cpp"
    "${COOP_SRC}/core/sync/CustomerHit.cpp"
    "${COOP_SRC}/core/sync/CustomerRoster.cpp"
    "${COOP_SRC}/core/sync/CustomerTasks.cpp"
    "${COOP_SRC}/core/sync/DecorationSync.cpp"
    "${COOP_SRC}/core/sync/DennisSync.cpp"
    "${COOP_SRC}/core/sync/DeliveryStatus.cpp"
    "${COOP_SRC}/core/sync/DeliverySync.cpp"
    "${COOP_SRC}/core/sync/DriveOwner.cpp"
    "${COOP_SRC}/core/sync/EngineState.cpp"
    "${COOP_SRC}/core/sync/EntityTable.cpp"
    "${COOP_SRC}/core/sync/EventSync.cpp"
    "${COOP_SRC}/core/sync/FieldSync.cpp"
    "${COOP_SRC}/core/sync/FuelPriceSync.cpp"
    "${COOP_SRC}/core/sync/FuelOrderSync.cpp"
    "${COOP_SRC}/core/sync/FuelTankSync.cpp"
    "${COOP_SRC}/core/sync/GarageCredits.cpp"
    "${COOP_SRC}/core/sync/GarageSync.cpp"
    "${COOP_SRC}/core/sync/LiftRestore.cpp"
    "${COOP_SRC}/core/sync/GarbageOrder.cpp"
    "${COOP_SRC}/core/sync/Interpolator.cpp"
    "${COOP_SRC}/core/sync/ItemMotion.cpp"
    "${COOP_SRC}/core/sync/ItemTable.cpp"
    "${COOP_SRC}/core/sync/KeyBuySync.cpp"
    "${COOP_SRC}/core/sync/KeyPickupSync.cpp"
    "${COOP_SRC}/core/sync/LitterSync.cpp"
    "${COOP_SRC}/core/sync/LoanSync.cpp"
    "${COOP_SRC}/core/sync/LockTable.cpp"
    "${COOP_SRC}/core/sync/MailListSync.cpp"
    "${COOP_SRC}/core/sync/MailSync.cpp"
    "${COOP_SRC}/core/sync/MapPurchase.cpp"
    "${COOP_SRC}/core/sync/MoneySync.cpp"
    "${COOP_SRC}/core/sync/NozzleTable.cpp"
    "${COOP_SRC}/core/sync/PlacementSync.cpp"
    "${COOP_SRC}/core/sync/PurchaseRefusal.cpp"
    "${COOP_SRC}/core/sync/PuppetLookPick.cpp"
    "${COOP_SRC}/core/sync/ChallengeSync.cpp"
    "${COOP_SRC}/core/sync/QuestSync.cpp"
    "${COOP_SRC}/core/sync/RegisterTotalsSync.cpp"
    "${COOP_SRC}/core/sync/RepairFeed.cpp"
    "${COOP_SRC}/core/sync/RegisterWearSync.cpp"
    "${COOP_SRC}/core/sync/ServeClaims.cpp"
    "${COOP_SRC}/core/sync/SettleBlend.cpp"
    "${COOP_SRC}/core/sync/StateDigest.cpp"
    "${COOP_SRC}/core/sync/StatCreditBook.cpp"
    "${COOP_SRC}/core/sync/StatsSync.cpp"
    "${COOP_SRC}/core/sync/StockReplica.cpp"
    "${COOP_SRC}/core/sync/StockSync.cpp"
    "${COOP_SRC}/core/sync/StorySync.cpp"
    "${COOP_SRC}/core/sync/StreamSettle.cpp"
    "${COOP_SRC}/core/sync/TankerHoseSync.cpp"
    "${COOP_SRC}/core/sync/ToggleSync.cpp"
    "${COOP_SRC}/core/sync/LotterySync.cpp"
    "${COOP_SRC}/core/sync/PopularitySync.cpp"
    "${COOP_SRC}/core/sync/ToolHold.cpp"
    "${COOP_SRC}/core/sync/ToolSync.cpp"
    "${COOP_SRC}/core/sync/TrunkSync.cpp"
    "${COOP_SRC}/core/sync/UnlockSync.cpp"
    "${COOP_SRC}/core/sync/VehicleCall.cpp"
    "${COOP_SRC}/core/sync/VehicleFuelSync.cpp"
    "${COOP_SRC}/core/sync/VehicleStates.cpp"
    "${COOP_SRC}/core/sync/WallPaintSync.cpp"
    "${COOP_SRC}/core/sync/WallSwapSync.cpp"
    "${COOP_SRC}/core/sync/WashMeasure.cpp"
    "${COOP_SRC}/core/sync/WashPistolSync.cpp"
    "${COOP_SRC}/core/sync/WheelSpin.cpp"
    "${COOP_SRC}/core/sync/WorkerEnergy.cpp"
    "${COOP_SRC}/core/sync/WorkerPairing.cpp"
    "${COOP_SRC}/core/sync/WorkerPlanRules.cpp"
    "${COOP_SRC}/core/sync/WorkerRoster.cpp"
    "${COOP_SRC}/core/tools/ClockJump.cpp"
    "${COOP_SRC}/core/tools/Pins.cpp"
    "${COOP_SRC}/core/tools/ToolLog.cpp"
    "${COOP_SRC}/core/tools/ToolPresets.cpp"
    "${COOP_SRC}/core/tools/ToolRows.cpp"
    "${COOP_SRC}/core/tools/UnlockPresets.cpp"
    "${COOP_SRC}/net/EnetThread.cpp"
    "${COOP_SRC}/net/EnetTransport.cpp"
    "${COOP_SRC}/net/LossyTransport.cpp"
    "${COOP_SRC}/net/MultiTransport.cpp"
    "${COOP_SRC}/net/SteamLobby.cpp"
    "${COOP_SRC}/net/SteamTransport.cpp"
    "${COOP_SRC}/platform/Config.cpp"
    "${COOP_SRC}/platform/LogFiles.cpp"
    "${COOP_SRC}/platform/SaveBackups.cpp"
    "${COOP_SRC}/platform/SaveGuard.cpp"
    "${COOP_SRC}/platform/WorldSave.cpp"
    "${COOP_SRC}/platform/steam/SteamApi.cpp"
    "${COOP_SRC}/platform/steam/SteamCallbacks.cpp"
    "${COOP_SRC}/platform/steam/SteamNetworking.cpp"
    "${TRACER_SRC}/TraceFilter.cpp"
    "${TRACER_SRC}/TraceText.cpp"
    "${REPO_ROOT}/mod/common/Ini.cpp"
)
target_include_directories(GSSCoopTests PRIVATE "${COOP_SRC}" "${REPO_ROOT}/mod" "${TRACER_SRC}" "${REPO_ROOT}/external/enet/include")
target_link_libraries(GSSCoopTests PRIVATE enet)
if(MSVC)
    target_compile_options(GSSCoopTests PRIVATE /W4 /permissive- /utf-8 /MP /bigobj)
endif()
# The Message variant in Protocol.h costs seconds per file, so precompile it. The mod build
# compiles core/ without this PCH, so a missing include there still fails somewhere.
target_precompile_headers(GSSCoopTests PRIVATE
    "${COOP_SRC}/core/protocol/Protocol.h"
    "${COOP_SRC}/core/session/MessageRouter.h"
    "${COOP_SRC}/core/session/Session.h"
    <algorithm>
    <cstdint>
    <map>
    <optional>
    <set>
    <string>
    <variant>
    <vector>
)
# enet is C and builds as its own target, so it is unaffected.

option(GSS_ASAN "Build the tests with AddressSanitizer (build.ps1 -Tests -Asan)" OFF)
if(MSVC AND GSS_ASAN)
    # ASan can't be combined with the runtime checks Debug turns on by default
    string(REPLACE "/RTC1" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
    string(REPLACE "/RTC1" "" CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG}")
    target_compile_options(GSSCoopTests PRIVATE /fsanitize=address)
    target_link_options(GSSCoopTests PRIVATE /INCREMENTAL:NO)
endif()
