# GSSCoop UE4SS C++ mod. Built from the root CMakeLists (needs the UE4SS target).
# Sources are listed explicitly; keep the layering from docs/CONVENTIONS.md (game -> net -> core).
set(TARGET GSSCoop)

add_library(${TARGET} SHARED
    src/dllmain.cpp

    src/core/Actions.cpp
    src/core/Authority.cpp
    src/core/CustomerRoster.cpp
    src/core/CustomerTasks.cpp
    src/core/Bytes.cpp
    src/core/ClockSync.cpp
    src/core/EntityTable.cpp
    src/core/HookTable.cpp
    src/core/Interpolator.cpp
    src/core/LockTable.cpp
    src/core/MoneySync.cpp
    src/core/Protocol.cpp
    src/core/ProtocolRead.cpp
    src/core/Session.cpp
    src/core/SessionWorld.cpp
    src/core/StockSync.cpp
    src/core/UiState.cpp
    src/core/WorldTransfer.cpp

    src/net/EnetTransport.cpp
    src/net/MultiTransport.cpp
    src/net/SteamLobby.cpp
    src/net/SteamTransport.cpp

    src/platform/Config.cpp
    src/platform/SaveGuard.cpp
    src/platform/SteamApi.cpp
    src/platform/SteamCallbacks.cpp
    src/platform/SteamNetworking.cpp
    src/platform/WorldSave.cpp

    src/game/ClientAuthority.cpp
    src/game/ClientSaves.cpp
    src/game/CarPaint.cpp
    src/game/CashRegister.cpp
    src/game/CarReplicas.cpp
    src/game/CustomerAnimState.cpp
    src/game/ReplicaSpawn.cpp
    src/game/WalkerReplicas.cpp
    src/game/ClockShare.cpp
    src/game/CustomerShare.cpp
    src/game/CustomerTaskRead.cpp
    src/game/CoopController.cpp
    src/game/CoopJoin.cpp
    src/game/CoopPanel.cpp
    src/game/EntityRegistry.cpp
    src/game/FunctionCall.cpp
    src/game/HookProbe.cpp
    src/game/HookRegistry.cpp
    src/game/LocalPlayer.cpp
    src/game/MainMenuButtons.cpp
    src/game/Log.cpp
    src/game/MoneyShare.cpp
    src/game/NetStack.cpp
    src/game/PauseGuard.cpp
    src/game/Overlay.cpp
    src/game/PuppetManager.cpp
    src/game/QueueNotifications.cpp
    src/game/RemoteCheckout.cpp
    src/game/SaveShare.cpp
    src/game/SessionUi.cpp
    src/game/ShelfShare.cpp
    src/game/StationLocks.cpp
    src/game/WarehouseShare.cpp
    src/game/Wallet.cpp
    src/game/WorldJoin.cpp
)

target_include_directories(${TARGET} PRIVATE
    src
    "${PROJECT_SOURCE_DIR}/external/enet/include"
)
target_link_libraries(${TARGET} PUBLIC UE4SS PRIVATE GSSCommon enet)
