# Drift Syndicate 2 (DS2) — Multiplayer C++ & Blueprint Learning Guide

Welcome! This guide is written specifically for a **Blueprint-comfortable Unreal Engine developer** who wants to understand, navigate, and maintain the DS2 multiplayer C++ codebase without guesswork.

Instead of drowning in C++ syntax up front, we start with the **big picture**, walk through each piece in plain English, trace the **exact 11-step gameplay flow**, and then unpack every C++ keyword (`UCLASS`, `UPROPERTY`, `UFUNCTION`, pointers, RPCs, replication) using **real code from your DS2 files**.

> **Status Note (Truth & Verification)**
> - **Code & Assets**: All C++ classes, DataAssets, maps, and `WBP_Multiplayer` reparenting described here are implemented in the repository.
> - **Tested in Automation**: 6 headless UE automation tests (`DS2.*`) compiled and passed against the `DS2Editor` build, and both `DS2Editor` and `DS2` (`DS2.exe`) compiled cleanly.
> - **Not Yet Verified Live**: Live Epic Online Services (EOS) Account Portal login, two-account EOS P2P lobby discovery/joining, live seamless travel across two machines, live DriftMaster multi-car movement replication, and Windows ↔ Android cross-play have **not** been executed yet.

---

## PART 1 — PROJECT STRUCTURE

Everything C++ lives inside `Source/DS2/` and compiles into the `DS2` game module (configured in `Source/DS2/DS2.Build.cs`). Below is every newly created or extended C++ file, what it owns, what depends on it, and where you see it in Unreal Editor.

### 1.1 Big-Picture Dependency Map

```
+-------------------------------------------------------------------------+
|                   GAME INSTANCE LAYER (Survives Map Travel)             |
|                                                                         |
|   UDS2CatalogSubsystem          UDS2OnlineSubsystem                     |
|   (Reads DA_VehicleCatalog      (EOS Login, Host/Find/Join/Leave,       |
|    & DA_TrackCatalog)            SelectedVehicleId, ServerCache)        |
+------------------+-----------------------------------+------------------+
                   |                                   |
     +-------------+-------------+         +-----------+-----------+
     v                           v         v                       v
+---------+               +---------------+                 +---------------+
|  MYMAP  |               |   LobbyMap    |   Seamless      |  MainMap /    |
| (Menu & |               | (Multiplayer  |   ServerTravel  | CompactDrift  |
| Garage) |               |    Lobby)     | --------------> |    Circuit    |
+----+----+               +-------+-------+                 +-------+-------+
     |                            |                                 |
     v                            v                                 v
ADS2MenuGameMode         ADS2LobbyGameMode                 ADS2RaceGameMode
ADS2MenuPlayerController ADS2LobbyPlayerController         ADS2RacePlayerController
ADS2GarageShowroom       ADS2LobbyGameState                ADS2RaceGameState
WBP_Multiplayer          ADS2PlayerState  <-- copied -->   ADS2PlayerState
                         ADS2LobbyShowroomManager          BP_DriftDemo / GT /
                         UDS2LobbyWidget                   Offroad / Tuner (Pawn)
```

### 1.2 Every C++ Class in `Source/DS2/`

| File(s) | C++ Class / Types | Responsibility | Depends On | Interacts With (Editor / Blueprint) |
|---|---|---|---|---|
| `DS2CatalogTypes.h` | `FDS2WheelVisualSpec`, `FDS2VehicleDefinition`, `FDS2TrackDefinition` | Pure data structs describing one vehicle (ID, meshes, wheel offsets, stats, driveable Pawn class) or one track (ID, map soft ref, name). | Engine `UStaticMesh`, `UWorld`, `APawn` | Edited in `DA_VehicleCatalog` & `DA_TrackCatalog` DataAssets; readable as Blueprint structs. |
| `DS2VehicleCatalog.h/.cpp` | `UDS2VehicleCatalog` | `UPrimaryDataAsset` holding an array of `FDS2VehicleDefinition` entries and lookup helpers. | `DS2CatalogTypes.h` | `Content/DS2/Data/DA_VehicleCatalog.uasset` in Content Browser. |
| `DS2TrackCatalog.h/.cpp` | `UDS2TrackCatalog` | `UPrimaryDataAsset` holding an array of `FDS2TrackDefinition` entries and lookup helpers. | `DS2CatalogTypes.h` | `Content/DS2/Data/DA_TrackCatalog.uasset` in Content Browser. |
| `DS2CatalogSubsystem.h/.cpp` | `UDS2CatalogSubsystem` | `UGameInstanceSubsystem` that loads the two DataAssets (or built-in defaults if missing), validates IDs, checks map existence on disk, and resolves Pawn classes. | `UDS2VehicleCatalog`, `UDS2TrackCatalog` | Accessible from any Blueprint via `Get Game Instance Subsystem (DS2CatalogSubsystem)`. |
| `DS2OnlineSubsystem.h/.cpp` | `UDS2OnlineSubsystem`, `FDS2SessionInfo`, `EDS2ConnectionState` | Existing EOS subsystem extended with Garage `SelectedVehicleId`, `HostLobbySession`, `UpdateLobbySessionMetadata`, `StartSoloRace`, `?VehicleId=` travel attachment, and server vehicle cache. | `UDS2CatalogSubsystem`, `OnlineSubsystemEOS` | Accessible from any Blueprint via `Get Game Instance Subsystem (DS2OnlineSubsystem)`. |
| `DS2PlayerState.h/.cpp` | `ADS2PlayerState` | Shared replicated `APlayerState` for both Lobby and Race: holds `SelectedVehicleId`, `bVehicleLocked`, `bIsReady`, `bIsHost`, `LobbySlotIndex`, `DisplayPlayerName`, `PlayerUniqueKey`. | `APlayerState` | Used by `ADS2LobbyGameMode`, `ADS2RaceGameMode`, `ADS2LobbyShowroomManager`, `UDS2LobbyWidget`. |
| `DS2LobbyGameState.h/.cpp` | `ADS2LobbyGameState`, `EDS2LobbyPhase` | Replicates lobby-wide state to all players: `SelectedTrackId`, `LobbyPhase`, `MaxLobbyPlayers`, `LobbyStatusMessage`, `bCanStartRace`. | `ADS2PlayerState` | Read by `UDS2LobbyWidget` and `ADS2LobbyShowroomManager` on clients and server. |
| `DS2LobbyGameMode.h/.cpp` | `ADS2LobbyGameMode` | Server-only authority in `LobbyMap`: validates joins, locks vehicles, assigns slots, enforces host-only track selection, checks readiness, and triggers seamless `ServerTravel` to the race map. | `ADS2LobbyGameState`, `ADS2PlayerState`, `ADS2LobbyPlayerController`, `UDS2CatalogSubsystem`, `UDS2OnlineSubsystem` | Set as `GameMode Override` on `/Game/Maps/LobbyMap`. |
| `DS2LobbyPlayerController.h/.cpp` | `ADS2LobbyPlayerController` | Runs on each player in `LobbyMap`: sends Server RPCs (`ServerSubmitInitialProfile`, `ServerSetReady`, `ServerSelectTrack`, `ServerStartRace`), aims `LobbyCamera`, spawns `UDS2LobbyWidget`. | `UDS2LobbyWidget`, `ADS2LobbyGameMode`, `ADS2PlayerState`, `UDS2OnlineSubsystem` | Spawned automatically by `ADS2LobbyGameMode` per player. |
| `DS2VehiclePreviewActor.h/.cpp` | `ADS2VehiclePreviewActor` | Lightweight non-driveable `AActor` with 5 `UStaticMeshComponent`s (body + 4 wheels), zero physics, zero collision, `bReplicates=false`. | `FDS2VehicleDefinition` | Spawned locally by `ADS2GarageShowroom` (`MYMAP`) and `ADS2LobbyShowroomManager` (`LobbyMap`). |
| `DS2GarageShowroom.h/.cpp` | `ADS2GarageShowroom` | Placed actor in `MYMAP` that spawns and updates one rotating `ADS2VehiclePreviewActor` for the local garage UI. | `ADS2VehiclePreviewActor`, `UDS2CatalogSubsystem`, `UDS2OnlineSubsystem` | Placed in `/Game/MYMAP` (`DS2GarageShowroom`). |
| `DS2LobbyShowroomManager.h/.cpp` | `ADS2LobbyShowroomManager` | Placed actor in `LobbyMap` that watches `ADS2LobbyGameState::PlayerArray` and spawns/destroys local `ADS2VehiclePreviewActor` + 3D nameplates on 8 pads. | `ADS2LobbyGameState`, `ADS2PlayerState`, `ADS2VehiclePreviewActor`, `UDS2CatalogSubsystem` | Placed in `/Game/Maps/LobbyMap` (`DS2LobbyShowroomManager`). |
| `DS2MenuGameMode.h/.cpp` | `ADS2MenuGameMode` | Startup menu GameMode (`DefaultPawnClass = nullptr` so no car spawns in the menu). | `ADS2MenuPlayerController`, `ADS2PlayerState` | Set as `GameMode Override` on `/Game/MYMAP` and `GlobalDefaultGameMode` in `DefaultEngine.ini`. |
| `DS2MenuPlayerController.h/.cpp` | `ADS2MenuPlayerController` | Sets `GarageCamera` view target, switches to `UIOnly` input, spawns `WBP_Multiplayer`. | `UDS2MultiplayerWidget`, `ADS2GarageShowroom` | Spawned in `/Game/MYMAP`. |
| `DS2RaceGameState.h/.cpp` | `ADS2RaceGameState`, `EDS2RacePhase` | Replicates `ActiveTrackId` and `RacePhase` during a race. | `AGameStateBase` | Spawned by `ADS2RaceGameMode` on race maps. |
| `DS2RaceGameMode.h/.cpp` | `ADS2RaceGameMode` | Authoritative race GameMode: resolves each player's locked `SelectedVehicleId` to the DriftMaster Pawn Blueprint (`BP_*Demo_C`) and picks grid `PlayerStart`s. | `ADS2RaceGameState`, `ADS2PlayerState`, `ADS2RacePlayerController`, `UDS2CatalogSubsystem`, `UDS2OnlineSubsystem` | Set as `GameMode Override` on `/Game/DriftMaster/Maps/MainMap` and `/Game/Maps/CompactDriftCircuit`. |
| `DS2RacePlayerController.h/.cpp` | `ADS2RacePlayerController` | Restores `GameOnly` driving input and hides cursor once a player arrives in a race map and possesses their car. | `APlayerController` | Spawned by `ADS2RaceGameMode`; works alongside `BP_MainDriftController`. |
| `DS2UIStyle.h` | `DS2UIStyle` namespace, `UDS2ButtonActionTag` | Shared dark-slate / amber colors, UMG text/button/border factory helpers, and dynamic button click tag proxy. | `UMG`, `SlateCore` | Used by `UDS2MultiplayerWidget` and `UDS2LobbyWidget`. |
| `DS2MultiplayerWidget.h/.cpp` | `UDS2MultiplayerWidget`, `EDS2MultiplayerPage` | C++ base widget for `WBP_Multiplayer`: EOS Login, Garage vehicle selector, Host/Join session browser, and In-Race Pause overlay. | `UDS2OnlineSubsystem`, `UDS2CatalogSubsystem`, `ADS2MenuPlayerController`, `DS2UIStyle.h` | Parent class of `/Game/DriftMaster/Blueprints/Hud/WBP_Multiplayer`. |
| `DS2LobbyWidget.h/.cpp` | `UDS2LobbyWidget` | C++ lobby UI: driver roster, locked-car notice, host-only track list, Ready button, Start Race button, Leave Lobby button. | `ADS2LobbyGameState`, `ADS2PlayerState`, `ADS2LobbyPlayerController`, `UDS2CatalogSubsystem`, `DS2UIStyle.h` | Created by `ADS2LobbyPlayerController`. |
| `DS2EditorHelpers.h/.cpp` | `UDS2EditorHelpers` | Editor-only (`#if WITH_EDITOR`) Blueprint utility used once via Python to clear old LAN nodes and reparent `WBP_Multiplayer`. | `UnrealEd`, `Kismet` | Compiled out in packaged game builds (`DS2.exe`). |
| `DS2MultiplayerTests.cpp` | 6 `IMPLEMENT_SIMPLE_AUTOMATION_TEST` classes | Editor automation tests verifying catalog, locking, lobby authority, preview actor, race vehicle resolution, and widget construction (`#if WITH_DEV_AUTOMATION_TESTS`). | All `DS2` systems above | Run from Session Frontend or `UnrealEditor-Cmd -ExecCmds="Automation RunTests DS2."`. |

---

## PART 2 — ARCHITECTURE (IN PLAIN ENGLISH)

Think of DS2's multiplayer architecture as **three separate layers** that never step on each other's toes:

1. **The Travel Agency (`UDS2OnlineSubsystem`)**: Handles Epic Online Services accounts, creating/finding/joining EOS sessions, and traveling between servers. It does *not* know how cars drive or who is allowed to change tracks.
2. **The Rulebook & Referee (`CatalogSubsystem`, `LobbyGameMode`, `RaceGameMode`, `PlayerState`, `GameState`)**: Decides what cars and tracks legally exist, locks each player's car choice on the server, enforces that only the host can change the track or start the race, and spawns the real DriftMaster cars.
3. **The Stage & Controls (`Showroom Actors`, `UMG Widgets`, `DriftMaster Pawns`)**: Draws the 3D preview cars in the Garage and Lobby, draws menus/rosters, and hands over to DriftMaster (`BP_MainDriftController`) once the race starts.

### Subsystem-by-Subsystem Breakdown

- **EOS Online Subsystem (`UDS2OnlineSubsystem`)**
  - Lives on the `UGameInstance`, so it **never gets destroyed when maps change** (`MYMAP` → `LobbyMap` → `MainMap`).
  - Talks to Epic's `OnlineSubsystemEOS` plugin to log in (`accountportal`), advertise a lobby (`CreateSession`), search lobbies (`FindSessions`), join a lobby (`JoinSession` → EOS P2P `ClientTravel`), and clean up (`DestroySession`).
  - Also acts as a **suitcase** for your chosen `VehicleId` between the Garage (offline on `MYMAP`) and the Lobby (online on `LobbyMap`).

- **Vehicle Catalog (`UDS2VehicleCatalog`)**
  - A DataAsset (`DA_VehicleCatalog` in `Content/DS2/Data/`) acting as the **only legal list of player cars**.
  - Instead of letting a client say *"spawn `/Game/Whatever/CheatCar`"*, the client only sends a short ID like `gt` or `tuner`. The server looks up `gt` in the catalog to find `BP_GTDemo`.

- **Track Catalog (`UDS2TrackCatalog`)**
  - A DataAsset (`DA_TrackCatalog` in `Content/DS2/Data/`) acting as the **only legal list of race maps**.
  - Maps short IDs (`main_circuit`, `compact_circuit`) to actual `.umap` assets (`/Game/DriftMaster/Maps/MainMap`, `/Game/Maps/CompactDriftCircuit`).

- **Catalog Subsystem (`UDS2CatalogSubsystem`)**
  - Also lives on the `UGameInstance`. Loads `DA_VehicleCatalog` and `DA_TrackCatalog` on startup (and falls back to built-in C++ definitions if the DataAssets are missing).
  - Provides validation functions like `IsValidVehicleId` and `DoesTrackMapExist` (which checks the disk/pak via `FPackageName::DoesPackageExist`).

- **Garage and Vehicle Previews (`ADS2GarageShowroom` + `ADS2VehiclePreviewActor`)**
  - In `MYMAP`, you do **not** spawn a driveable `BP_DriftDemo` (that would run suspension ticks, engine audio, and input bindings behind the menu).
  - Instead, `ADS2GarageShowroom` spawns one local `ADS2VehiclePreviewActor` — just 5 static meshes (body + 4 wheels) with collision and physics turned off — and rotates it slowly like a car show turntable.

- **Lobby GameMode (`ADS2LobbyGameMode`)**
  - Runs **only on the host's machine (the server)** inside `LobbyMap`. Clients do *not* have a GameMode instance at all.
  - Inspects incoming connections (`PreLogin` / `InitNewPlayer`), locks each player's `VehicleId`, assigns slot `0..7`, rejects unauthorized RPCs (like a non-host trying to change tracks or a client trying to swap cars), checks readiness, and triggers `ServerTravel` to the chosen race map.

- **Lobby GameState (`ADS2LobbyGameState`)**
  - Created by the server and **automatically replicated to every connected client**.
  - Holds the public scoreboard of the lobby: which track is selected (`SelectedTrackId`), current phase (`WaitingForPlayers`, `ReadyToStart`, `StartingRace`), max capacity (`MaxLobbyPlayers`), status message, and the inherited `PlayerArray` (list of all `ADS2PlayerState`s).

- **PlayerState (`ADS2PlayerState`)**
  - Every player in the session has one `ADS2PlayerState`, replicated to **all** players so everyone can see everyone else's name, `[HOST]` tag, locked car ID, and Ready status.
  - Used by **both** `LobbyMap` and the Race maps so Unreal's `SeamlessTravel` copies your locked `SelectedVehicleId` straight from the Lobby into the Race!

- **PlayerController (`ADS2MenuPlayerController`, `ADS2LobbyPlayerController`, `ADS2RacePlayerController`)**
  - Represents a player's **brain/connection** rather than their car body.
  - Because `LobbyPlayerController` is **owned by that specific client**, Unreal allows that client to call `Server` RPCs on it (e.g., `ServerSetReady`, `ServerSelectTrack`). The server checks which `PlayerController` sent the RPC, so a client can never pretend to be another player or the host.

- **Showroom Manager (`ADS2LobbyShowroomManager`)**
  - Placed in `LobbyMap`. Runs locally on each machine (host and every client) with `bReplicates = false`.
  - Watches `ADS2LobbyGameState::PlayerArray`. Whenever a player joins, leaves, or toggles Ready, it spawns, updates, or destroys a local `ADS2VehiclePreviewActor` and a floating nameplate (`Name`, `Car`, `READY / NOT READY`) on one of the 8 showroom pads.

- **Race GameMode & GameState (`ADS2RaceGameMode`, `ADS2RaceGameState`)**
  - Runs when the host travels from `LobbyMap` to `MainMap` or `CompactDriftCircuit`.
  - `ADS2RaceGameMode` overrides `GetDefaultPawnClassForController` so instead of spawning one fixed `DefaultPawnClass` for everyone, it reads each player's locked `ADS2PlayerState::SelectedVehicleId` and spawns their exact DriftMaster Blueprint (`BP_DriftDemo`, `BP_GTDemo`, `BP_OffroadDemo`, or `BP_TunerDemo`).

- **DriftMaster Integration**
  - The spawned Pawns (`BP_DriftDemo_C`, etc.) are the **original untouched DriftMaster Blueprints** inheriting from `BP_MainDriftController`.
  - Once `ADS2RaceGameMode` spawns and possesses the Pawn and `ADS2RacePlayerController` restores `GameOnly` input, DriftMaster's own `BeginPlay`, `Tick`, `WBP_Gauge`, `BP_InputMapping`, `ServerDriveInput` RPCs, and vehicle physics take over completely.

---

## PART 3 — COMPLETE GAMEPLAY FLOW (STEP-BY-STEP CODE TRACE)

Here is every step of the player journey mapped to exact C++ classes and functions:

### Step 1: Player Logs into EOS
1. Game boots into `/Game/MYMAP` (`ADS2MenuGameMode` + `ADS2MenuPlayerController`).
2. `ADS2MenuPlayerController::BeginPlay()` loads `/Game/DriftMaster/Blueprints/Hud/WBP_Multiplayer.WBP_Multiplayer_C` (which inherits from `UDS2MultiplayerWidget`) and adds it to the viewport.
3. Player clicks **Login to EOS** → `UDS2MultiplayerWidget::OnLoginClicked()` calls `UDS2OnlineSubsystem::LoginToEOS()`.
4. `LoginToEOS()` opens the EOS Account Portal (`Credentials.Type = TEXT("accountportal")`).
5. EOS replies to `UDS2OnlineSubsystem::HandleLoginComplete(...)`, which broadcasts `OnEOSLoginComplete`.
6. `UDS2MultiplayerWidget::HandleEOSLoginComplete(...)` runs `RefreshAuthControls()`, enabling **Play Multiplayer**.

### Step 2: Player Chooses a Vehicle in the Multiplayer Garage
1. Player clicks **Play Multiplayer** → `UDS2MultiplayerWidget::OnPlayMultiplayerClicked()` switches to `EDS2MultiplayerPage::Garage` and lists vehicles from `UDS2CatalogSubsystem::GetAllVehicles()`.
2. Clicking any vehicle card runs `OnGarageVehicleCardClicked` → `SelectGarageVehicle(VehicleId)` → calls `ADS2MenuPlayerController::PreviewVehicleInGarage(VehicleId)` → `ADS2GarageShowroom::PreviewVehicleById(VehicleId)`.
3. `ADS2GarageShowroom` updates its local `ADS2VehiclePreviewActor::ApplyVehicleDefinition(VehicleDef)` so the rotating 3D car changes immediately.
4. Clicking **Lock Selection & Continue** runs `OnConfirmVehicleClicked()` → calls `UDS2OnlineSubsystem::SetSelectedVehicleId(PreviewedVehicleId)` (which validates the ID against `UDS2CatalogSubsystem::IsValidVehicleId`) and opens `EDS2MultiplayerPage::Matchmaking`.

### Step 3: Player Hosts a Lobby
1. Host clicks **Create Lobby** → `UDS2MultiplayerWidget::OnHostLobbyClicked()` calls `UDS2OnlineSubsystem::HostLobbySession(SelectedMaxPlayers)`.
2. `HostLobbySession` checks `IsEOSLoggedIn()` and `HasValidSelectedVehicle()`, then calls `HostSession(GetLobbyMapPath(), MaxPlayers)`.
3. `HostSession` creates the EOS Lobby session with `DS2TRACK`, `DS2STATE = "Lobby"`, `DS2HOST`, and `SEARCH_KEYWORDS = "DS2"`.
4. In `HandleCreateSessionComplete(...)`, the host's world executes:
   ```cpp
   const FString TravelURL = FString::Printf(TEXT("%s?listen?VehicleId=%s"), *PendingMapPath, *SelectedVehicleId.ToString());
   World->ServerTravel(TravelURL);
   ```
5. `/Game/Maps/LobbyMap` loads as a listen server (`NetDriverEOS` starts listening). `ADS2LobbyGameMode::InitNewPlayer` marks the local host controller as `bIsHost = true`, assigns `LobbySlotIndex = 0`, and locks their `VehicleId`.

### Step 4: Client Finds and Joins a Lobby
1. Client clicks **Search Available Lobbies** → `UDS2OnlineSubsystem::FindSessions(50)` queries EOS lobbies matching `SEARCH_KEYWORDS = "DS2"`.
2. `HandleFindSessionsComplete` populates `TArray<FDS2SessionInfo>` (`HostName`, `TrackName`, `CurrentPlayers`, `MaxPlayers`, `LobbyState`) and renders rows in `UDS2MultiplayerWidget::PopulateSessionResults`.
3. Client clicks **Join** → `UDS2OnlineSubsystem::JoinSessionByIndex(SearchResultIndex)` verifies the client is logged in, has a valid selected vehicle, and the lobby is open (`LobbyState != "InRace"` and `OpenSlots > 0`).
4. In `HandleJoinSessionComplete(...)`, EOS resolves the host P2P address (`ConnectString`), appends `?VehicleId=<SelectedVehicleId>`, and calls `Controller->ClientTravel(ConnectString, TRAVEL_Absolute)`.

### Step 5: Selected Vehicle Is Validated & Locked on the Server
1. **At connection time**: `ADS2LobbyGameMode::PreLogin` parses `?VehicleId=` from `Options` and rejects the connection immediately if a non-empty invalid ID is supplied.
2. **At login**: `ADS2LobbyGameMode::InitNewPlayer` calls `PS->AuthSetInitialVehicle(ValidVehicleId, true)` (setting `bVehicleLocked = true`) and stores it in `UDS2OnlineSubsystem::RecordServerValidatedVehicle`.
3. **Fallback / profile sync**: On the client, `ADS2LobbyPlayerController::TrySubmitInitialProfile()` calls the Server RPC `ServerSubmitInitialProfile(LocalVehicleId, Nickname)`. Inside `ADS2LobbyGameMode::HandleSubmitInitialProfile`:
   - If `PS->IsVehicleLocked()` is already `true`, any different `VehicleId` is **rejected** with `ClientNotifyLobbyError("Vehicle selection is locked for this lobby. Leave to change cars.")`.
   - If not yet locked, the server validates `Catalog->IsValidVehicleId(VehicleId)` and locks it permanently for the lobby.

### Step 6: Other Players See the Selected Car in the 3D Lobby
1. `ADS2PlayerState` replicates `SelectedVehicleId`, `DisplayPlayerName`, `bIsHost`, `bIsReady`, and `LobbySlotIndex` to every connected client.
2. On each client (and the host), `ADS2LobbyGameState::AddPlayerState` and `ADS2PlayerState::OnRep_PlayerLobbyData()` trigger `OnLobbyStateChanged`.
3. `ADS2LobbyShowroomManager::RefreshShowroom()` loops through `ADS2LobbyGameState::GetSortedLobbyPlayers()`, spawns a local `ADS2VehiclePreviewActor` at `GetPadWorldTransform(SlotIndex)`, calls `ApplyVehicleDefinition(VehicleDef)`, and updates the floating 3D nameplate.
4. `UDS2LobbyWidget::RefreshLobbyUI()` updates the left-hand driver roster with everyone's name, car name, and Ready status.

### Step 7: Player Marks Themselves Ready
1. Player clicks **Ready Up** in `UDS2LobbyWidget` → `OnReadyClicked()` → `ADS2LobbyPlayerController::ToggleReady()` → `ServerSetReady(bNewReady)`.
2. Server runs `ADS2LobbyGameMode::HandleSetReady(this, bNewReady)`: checks `PS->IsVehicleLocked()` and valid `SelectedVehicleId`, updates `PS->AuthSetReady(bNewReady)`, and runs `RefreshLobbyReadinessAndMetadata()`.
3. `RefreshLobbyReadinessAndMetadata()` runs `ValidateLobbyForRaceStart(Reason)` and sets `LobbyGS->AuthSetCanStartRace(bReadyToStart)` + `LobbyGS->AuthSetLobbyPhase(...)`.
4. `ADS2LobbyGameState` replicates `bCanStartRace` and `LobbyStatusMessage`, which enables **Start Race** on the host's `UDS2LobbyWidget` when all players are ready.

### Step 8: Host Selects a Track
1. In `UDS2LobbyWidget`, track buttons are only enabled when `LocalPS->IsHost()` is `true`.
2. Host clicks a track → `OnTrackButtonClicked` → `ADS2LobbyPlayerController::SelectTrack(TrackId)` → `ServerSelectTrack(TrackId)`.
3. `ADS2LobbyGameMode::HandleSelectTrack` verifies:
   - `PS->IsHost()` is `true` (otherwise rejects with `"Only the lobby host can change the track."`).
   - `Catalog->IsValidTrackId(TrackId)` and `Catalog->DoesTrackMapExist(TrackId)` are `true`.
4. Updates `LobbyGS->AuthSetSelectedTrackId(TrackId)` and calls `UDS2OnlineSubsystem::UpdateLobbySessionMetadata(...)` so EOS search results reflect the chosen track.

### Step 9: Host Starts the Race (Authoritative Transition)
1. Host clicks **Start Race** → `ADS2LobbyPlayerController::StartRace()` → `ServerStartRace()`.
2. `ADS2LobbyGameMode::HandleStartRace` verifies host identity and calls `ValidateLobbyForRaceStart` (checks non-empty lobby, every player has a valid locked `SelectedVehicleId`, every player has `bIsReady == true`, and `DoesTrackMapExist(SelectedTrackId)` is `true`).
3. Server sets `LobbyPhase = EDS2LobbyPhase::StartingRace`, updates EOS session `LobbyState` to `"InRace"`, caches every player's vehicle in `UDS2OnlineSubsystem::RecordServerValidatedVehicle`, and calls:
   ```cpp
   const FString TravelURL = MapPackagePath + TEXT("?game=/Script/DS2.DS2RaceGameMode?listen");
   World->ServerTravel(TravelURL);
   ```
4. Because `ADS2LobbyGameMode::bUseSeamlessTravel = true` and `TransitionMap=/Game/Maps/TransitionMap` is configured, Unreal Engine seamlessly transitions all connected clients over the **existing** `NetDriverEOS` P2P connection without disconnecting or creating a second EOS session.

### Step 10: Server Spawns DriftMaster Vehicles
1. During seamless travel into the race map, `ADS2PlayerState::CopyProperties(...)` copies `SelectedVehicleId`, `bVehicleLocked`, `bIsHost`, `LobbySlotIndex`, `DisplayPlayerName`, and `PlayerUniqueKey` onto the new race `ADS2PlayerState`.
2. `ADS2RaceGameMode::HandleSeamlessTravelPlayer` triggers `RestartPlayer(C)`.
3. `RestartPlayer` asks `ADS2RaceGameMode::GetDefaultPawnClassForController_Implementation(C)` what Pawn class to spawn. It resolves `PS->GetSelectedVehicleId()` through `UDS2CatalogSubsystem::ResolveDriveableVehicleClass(...)` (e.g., `"gt"` → `BP_GTDemo_C`).
4. `RestartPlayer` asks `ADS2RaceGameMode::ChoosePlayerStart_Implementation(C)` for the spawn spot, selecting the player's `LobbySlotIndex` grid `PlayerStart` (or the safest unoccupied `PlayerStart`).
5. The server spawns the DriftMaster Blueprint Pawn at that grid location.

### Step 11: Players Possess Their Vehicles and Race
1. `RestartPlayer` calls `Controller->Possess(NewPawn)` on the server and `ADS2RacePlayerController::ClientPrepareForRace()`.
2. `ADS2RacePlayerController::RestoreDrivingInputMode()` hides the mouse cursor and sets `FInputModeGameOnly`.
3. On the owning client, `BP_MainDriftController`'s `Event Tick` sees `IsPlayerControlled() && IsLocallyControlled() && !LocalDriverReady`, spawns `WBP_Gauge`, adds `BP_InputMapping`, and starts sending `ServerDriveInput` / `ServerDriveEdge` RPCs to the server-owned Pawn.

---

## PART 4 — C++ CONCEPTS USED IN DS2 (FOR BLUEPRINT DEVELOPERS)

Every concept below is explained in plain English alongside real lines from your DS2 source files.

### 1. Classes and Inheritance (`class Child : public Parent`)
In Blueprint, when you click **Class Settings → Parent Class** (e.g., `BP_DriftDemo` inherits from `BP_MainDriftController`), that is **inheritance**. In C++, you write `: public ParentClass` after the class name:

```cpp
// Source/DS2/DS2PlayerState.h (line 14)
class DS2_API ADS2PlayerState : public APlayerState
```
- `ADS2PlayerState` gets everything `APlayerState` already has (like `GetPlayerName()`, `GetPlayerId()`, replication) and adds DS2 fields (`SelectedVehicleId`, `bIsReady`).
- Notice Unreal naming prefixes: `A` = Actor (`ADS2PlayerState`), `U` = non-Actor UObject/Widget/Subsystem (`UDS2OnlineSubsystem`), `F` = plain struct (`FDS2VehicleDefinition`), `E` = Enum (`EDS2LobbyPhase`).

### 2. Pointers (`*`) and References (`&`)
In Blueprint, an **Object Reference** variable (like a blue `Player State Object Reference` pin) is actually a **pointer** in C++:
- **Pointer (`ADS2PlayerState* PS`)**: Holds the memory address of an Actor/Object, or `nullptr` ("Is Not Valid" in Blueprint). You access members with `->`, and you **must check** `if (PS)` (like `IsValid`) before using it!
  ```cpp
  // Source/DS2/DS2LobbyGameMode.cpp (lines 255-259)
  ADS2PlayerState* PS = RequestingPC->GetPlayerState<ADS2PlayerState>();
  if (!PS)
  {
      return;
  }
  ```
- **`TObjectPtr<T>`**: Modern UE5 wrapper around a pointer inside `UPROPERTY()` member variables (so Unreal's garbage collector knows your class is holding onto that widget or mesh component).
- **Reference (`const FString& ErrorMessage`)**: Think of a Blueprint **"Pass-by-Reference"** input pin that cannot be null. Using `const FString&` avoids copying the whole string in memory while promising the function will not modify it.

### 3. `UObject` vs `AActor`
- **`UObject`** (`UDS2VehicleCatalog`, `UDS2OnlineSubsystem`, `UDS2MultiplayerWidget`): Exists in memory or as an asset, has no 3D position/transform in a level.
- **`AActor`** (`ADS2VehiclePreviewActor`, `ADS2LobbyGameMode`, `ADS2PlayerState`): Lives inside a `UWorld` (level), can have components, replication, `BeginPlay()`, and `Tick()`.

### 4. `UCLASS()`, `UPROPERTY()`, and `UFUNCTION()`
Unreal's **Unreal Header Tool (UHT)** scans `.h` files for these macros so the Engine, Garbage Collector, Networking, and Blueprints can see your C++ code:
- **`UCLASS()`**: Registers the class with Unreal Reflection (making it show up in Blueprint parent pickers and World Settings GameMode dropdowns).
- **`UPROPERTY(...)`**: Exposes a variable to Unreal's garbage collector, Editor Details panel, Replication, and/or Blueprints.
- **`UFUNCTION(...)`**: Exposes a function to Blueprints, Networking RPCs, or `OnRep_` callbacks.

### 5. `BlueprintCallable`, `BlueprintPure`, and `BlueprintReadOnly`
- **`BlueprintCallable`**: Creates a Blueprint node with **white execution wires** (`exec` in/out). Used for actions that change state (`ToggleReady()`, `LoginToEOS()`).
- **`BlueprintPure`**: Creates a green/compact Blueprint node **without** white execution pins — just reads a value (`IsVehicleLocked()`, `IsEOSLoggedIn()`).
- **`BlueprintReadOnly`** (on `UPROPERTY`): Blueprints can **Get** this variable, but cannot **Set** it directly (protecting server-owned data from accidental Blueprint edits).

```cpp
// Source/DS2/DS2PlayerState.h (lines 28-29 & 58-59)
UFUNCTION(BlueprintPure, Category = "DS2|Player")
bool IsVehicleLocked() const { return bVehicleLocked; }

UPROPERTY(ReplicatedUsing = OnRep_PlayerLobbyData, BlueprintReadOnly, Category = "DS2|Player")
FName SelectedVehicleId = NAME_None;
```

### 6. Delegates (`Event Dispatchers` in Blueprint)
A **Delegate** in C++ is the exact same thing as a Blueprint **Event Dispatcher**: one class announces *"something happened!"* without needing to know who is listening.
- `DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(...)` defines the event signature.
- `UPROPERTY(BlueprintAssignable)` lets any Blueprint or C++ class bind to it (`AddDynamic` in C++, or **Assign / Bind Event** in Blueprint).

```cpp
// Source/DS2/DS2PlayerState.h (lines 7 & 54-55)
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDS2PlayerStateUpdated, ADS2PlayerState*, PlayerState);
...
UPROPERTY(BlueprintAssignable, Category = "DS2|Player")
FOnDS2PlayerStateUpdated OnPlayerLobbyDataUpdated;
```

### 7. Server RPCs and Client RPCs
In Blueprint, these are Custom Events with **Replicates: Run on Server** or **Run on Owning Client**.
- **`UFUNCTION(Server, Reliable)`**: Called by the owning client; executes **on the server**. In C++, you declare `ServerSetReady(bool bNewReady);` in the `.h`, and write the body as `ServerSetReady_Implementation(bool bNewReady)` in the `.cpp`.
- **`UFUNCTION(Client, Reliable)`**: Called by the server; executes **only on that player's client**.

```cpp
// Source/DS2/DS2LobbyPlayerController.h (lines 44-54)
UFUNCTION(Server, Reliable)
void ServerSetReady(bool bNewReady);

UFUNCTION(Client, Reliable)
void ClientNotifyLobbyError(const FString& ErrorMessage);
```
- **Why `Reliable`?** Menu clicks (Ready, Select Track, Start Race, Error messages) happen rarely and *must* arrive — unlike steering input every frame.

### 8. Replicated Variables (`DOREPLIFETIME` & `OnRep_`)
In Blueprint, you tick **Replication: RepNotify** on a variable. In C++, that takes two steps:
1. Mark the property with `Replicated` or `ReplicatedUsing = OnRep_PlayerLobbyData` in the `.h`.
2. Register it inside `GetLifetimeReplicatedProps` in the `.cpp`:
   ```cpp
   // Source/DS2/DS2PlayerState.cpp (lines 12-23)
   void ADS2PlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
   {
       Super::GetLifetimeReplicatedProps(OutLifetimeProps);

       DOREPLIFETIME(ADS2PlayerState, SelectedVehicleId);
       DOREPLIFETIME(ADS2PlayerState, bVehicleLocked);
       DOREPLIFETIME(ADS2PlayerState, bIsReady);
       ...
   }
   ```
- **Important C++/Blueprint difference**: On clients, `OnRep_PlayerLobbyData()` runs automatically when new values arrive from the server. On the **listen-server host**, `OnRep_` does *not* fire automatically when the server sets its own variable — that's why `ADS2PlayerState::AuthSetReady` explicitly calls `NotifyLobbyDataUpdated()` on the server too!

### 9. Getters and Setters (Protecting Authority)
In `ADS2PlayerState`, `SelectedVehicleId` and `bIsReady` are `protected`. Nobody outside the class can write `PS->bIsReady = true;` directly. Instead:
- Anyone can read via **getters** (`IsReady()`, `GetSelectedVehicleId()`).
- Only server-side GameMode code calls the **`AuthSet...`** mutators (`AuthSetReady`, `AuthSetInitialVehicle`), and each mutator begins with `if (!HasAuthority()) { return; }` as a second safety lock.

### 10. Constructors vs `BeginPlay` and `Initialize`
- **Constructor** (`ADS2LobbyGameMode::ADS2LobbyGameMode()`): Runs **once when the class blueprint/CDO is loaded** (even inside the Editor before pressing Play!). Use constructors ONLY to set default properties and create default subobjects (`CreateDefaultSubobject`). **Never** call `GetWorld()`, spawn actors, or look for players in a constructor.
- **`Initialize()`** (`UDS2CatalogSubsystem::Initialize`): Runs when the `UGameInstance` boots up at game start.
- **`BeginPlay()`** (`ADS2LobbyPlayerController::BeginPlay()`): Runs when the actor actually enters a live playing level. Safe to find cameras, spawn widgets, and access `GetWorld()`.

### 11. `GameMode` vs `GameState` vs `PlayerState`
| Class | Exists On | Lifetime | Put Here |
|---|---|---|---|
| `GameModeBase` (`ADS2LobbyGameMode`, `ADS2RaceGameMode`) | **Server ONLY** | Current map | Rules, permissions, validation, spawning Pawns, `ServerTravel`. |
| `GameStateBase` (`ADS2LobbyGameState`, `ADS2RaceGameState`) | Server + **All Clients** | Current map | Match/lobby phase, selected track, `PlayerArray`, countdowns. |
| `PlayerState` (`ADS2PlayerState`) | Server + **All Clients** (1 per player) | Current map (copied across `SeamlessTravel`) | Player name, host flag, locked `SelectedVehicleId`, Ready status, grid slot. |

### 12. Ownership and Authority
- **Authority (`HasAuthority()`)**: True ONLY on the machine running the server (the Host in a listen server). Clients have `HasAuthority() == false` for replicated game actors. All cheating prevention checks (`PS->IsHost()`, `Catalog->IsValidVehicleId()`, `PS->IsVehicleLocked()`) run under `HasAuthority()`.
- **Ownership (`IsLocalController()`)**: A `PlayerController` is *owned* by the client it belongs to. Only the owning client can trigger `Server` RPCs on their `PlayerController` and see their own local HUD (`UDS2LobbyWidget`, `WBP_Multiplayer`, `WBP_Gauge`).

---

## PART 5 — BLUEPRINT CONNECTIONS & EXPOSED APIS

If you want to inspect or extend the system from Blueprints without touching C++, these are the primary Blueprint-exposed nodes:

### 5.1 `UDS2OnlineSubsystem` (via `Get Game Instance Subsystem`)
- **`LoginToEOS()`** → Triggers Account Portal; fires **`OnEOSLoginComplete(bWasSuccessful, PlayerID)`**.
- **`LogoutFromEOS()`** → Destroys any active session, signs out; fires **`OnEOSLogoutComplete`**.
- **`IsEOSLoggedIn()` / `GetPlayerDisplayNickname()` / `GetEOSPlayerID()`** (Pure) → Read current auth state.
- **`SetSelectedVehicleId(VehicleId)`** → Validates against `UDS2CatalogSubsystem` and stores pre-join choice; fires **`OnSelectedVehicleChanged`**.
- **`HostLobbySession(MaxPlayers)`** → Requires login + valid vehicle; creates EOS lobby and server-travels to `/Game/Maps/LobbyMap?listen?VehicleId=...`; fires **`OnHostComplete`**.
- **`FindSessions(MaxResults)`** → Queries EOS lobbies tagged `"DS2"`; fires **`OnSessionSearchComplete(bWasSuccessful, Results, ErrorMessage)`**.
- **`JoinSessionByIndex(SearchResultIndex)`** → Joins selected EOS result and client-travels with `?VehicleId=...`; fires **`OnJoinComplete`**.
- **`ReturnToMainMenu()` / `LeaveSession()`** → Destroys EOS session (`DS2GameSession`) and returns to `MainMenuMapPath` (`/Game/MYMAP`).
- **`StartSoloRace(TrackId)`** → Opens the track locally with `game=/Script/DS2.DS2RaceGameMode` (no EOS session).

### 5.2 `UDS2CatalogSubsystem` (via `Get Game Instance Subsystem`)
- **`GetAllVehicles()` / `FindVehicleById(VehicleId, OutVehicle)`** → Returns vehicle structs for Garage/UI cards.
- **`IsValidVehicleId(VehicleId)`** (Pure) → True only for configured catalog IDs.
- **`GetAllTracks()` / `FindTrackById(TrackId, OutTrack)` / `DoesTrackMapExist(TrackId)`** → Returns existing project maps.

### 5.3 `ADS2LobbyPlayerController`, `ADS2LobbyGameState`, `ADS2PlayerState`
- On **`ADS2LobbyPlayerController`**: `ToggleReady()`, `SetReady(bool)`, `SelectTrack(FName TrackId)`, `StartRace()`, `LeaveLobby()` — each safely forwards to its `Server` RPC (`StartRace` and `SelectTrack` are rejected server-side unless the caller is Host).
- On **`ADS2LobbyGameState`**: `GetSortedLobbyPlayers()`, `GetSelectedTrackId()`, `GetLobbyPhase()`, `GetCurrentPlayerCount()`, `GetMaxLobbyPlayers()`, `CanStartRace()`, plus **`OnLobbyStateChanged`** dispatcher.
- On **`ADS2PlayerState`**: `GetSelectedVehicleId()`, `IsVehicleLocked()`, `IsReady()`, `IsHost()`, `GetLobbySlotIndex()`, `GetEffectiveDisplayName()`, plus **`OnPlayerLobbyDataUpdated`** dispatcher.

### 5.4 `ADS2GarageShowroom` & `ADS2LobbyShowroomManager`
- **`ADS2GarageShowroom::PreviewVehicleById(VehicleId)`**: Swaps the rotating static-mesh car on the `MYMAP` studio pad.
- **`ADS2LobbyShowroomManager::RefreshShowroom()`**: Reconciles the 8 lobby car pads and nameplates with `PlayerArray`.

---

## PART 6 — DRIFTMASTER INTEGRATION (PRESERVED VS. MODIFIED)

### What Was Preserved Unchanged
- **`Content/DriftMaster/Blueprints/BP_MainDriftController.uasset`**: Completely untouched. All DriftMaster suspension (`BP_SuspensionComp`), tire force math, drifting physics, audio (`MS_MA_EngineSound`, `MS_SkidSound`, `MS_TurboWhistle`), Niagara smoke/skids, HUD spawning (`WBP_Gauge`), Enhanced Input (`BP_InputMapping`), `ServerDriveInput` / `ServerDriveEdge` RPCs, `DriverPresentation` / `TirePresentation` / `PowertrainPresentation` replication, and `ServerChooseCar` remain intact.
- **All 4 Player Car Blueprints (`BP_DriftDemo`, `BP_GTDemo`, `BP_OffroadDemo`, `BP_TunerDemo`) & `BP_AI_DriftDemo`**: Completely untouched.
- **`BP_DriftGameMode.uasset` & `BP_DriftNetworkSession.uasset`**: Untouched (and `BP_DriftNetworkSession` is configured as `GameInstanceClass` in `DefaultEngine.ini` so `BP_MainDriftController`'s cast to `BP_DriftNetworkSession` continues to succeed).
- **`MainMap` Actors**: All existing track geometry, `BP_AI_TrackSpline`, `BP_DemoCourseSwitch`, trigger boxes, and `Multiplayer Grid 1`–`8` `PlayerStart`s were preserved.

### What Was Modified or Added Around DriftMaster
- **`WBP_Multiplayer.uasset`** (`/Game/DriftMaster/Blueprints/Hud/WBP_Multiplayer`): Reparented from `UUserWidget` to `UDS2MultiplayerWidget` with its old LAN `OpenLevel` graphs cleared. Because `BP_MainDriftController::OpenMultiplayerMenu()` (bound to the `M` key) already spawns `WBP_Multiplayer`, pressing `M` mid-race now opens the new EOS-aware In-Race Pause menu (`Resume Driving` / `Leave Session & Return to Main Menu`) without editing `BP_MainDriftController`.
- **World Settings `GameMode Override`**:
  - `/Game/MYMAP` changed from `BP_DriftGameMode` → `ADS2MenuGameMode` (with an elevated `GaragePlatform`, `DS2GarageShowroom`, and `GarageCamera` added).
  - `/Game/DriftMaster/Maps/MainMap` changed from `BP_DriftGameMode` → `ADS2RaceGameMode` (which ports `BP_DriftGameMode`'s clearance `ChoosePlayerStart` check into C++ and adds deterministic grid slot spawning + catalog vehicle spawning).
- **New Maps & DataAssets Created**:
  - `/Game/Maps/LobbyMap` (`ADS2LobbyGameMode`, `ADS2LobbyShowroomManager`, `LobbyCamera`)
  - `/Game/Maps/TransitionMap` (empty map for `SeamlessTravel`)
  - `/Game/Maps/CompactDriftCircuit` (standalone track map built from DriftMaster's `SM_CompactDriftCircuit` + 8 `PlayerStart`s)
  - `/Game/DS2/Data/DA_VehicleCatalog` and `/Game/DS2/Data/DA_TrackCatalog`

---

## PART 7 — TESTING: WHAT IS PROVEN VS. WHAT REMAINS UNVERIFIED

### 7.1 What the 6 Automation Tests Actually Prove
Executed via `UnrealEditor-Cmd.exe` (`-ExecCmds="Automation RunTests DS2.;Quit"`, all 6 passed with `EXIT CODE: 0`):

1. **`DS2.Catalog.Validation`**: Proves the 4 vehicle IDs (`drift`, `gt`, `offroad`, `tuner`) resolve to valid DriftMaster `APawn` subclasses, arbitrary strings are rejected, and both track maps exist on disk.
2. **`DS2.Online.VehiclePersistenceAndLocking`**: Proves `UDS2OnlineSubsystem::SetSelectedVehicleId` validates IDs and persists the choice, and `ADS2PlayerState::AuthSetInitialVehicle` refuses to overwrite a locked vehicle.
3. **`DS2.Lobby.AuthorityAndSecurity`**: Proves `ADS2LobbyGameMode`'s server methods reject post-lock car changes, reject non-host track changes, reject nonexistent tracks from the host, and keep `CanStartRace == false` until all players are ready.
4. **`DS2.Preview.NonDriveableShowroom`**: Proves `ADS2VehiclePreviewActor` loads the body and 4 wheel meshes for all 4 cars with `bReplicates = false`, `IsSimulatingPhysics() = false`, and `NoCollision`.
5. **`DS2.Race.VehicleResolutionAndGrid`**: Proves `ADS2RaceGameMode::GetDefaultPawnClassForController` resolves `BP_GTDemo` and `BP_OffroadDemo` from `ADS2PlayerState` and assigns distinct `PlayerStart`s.
6. **`DS2.Widgets.BuildAndConstruct`**: Proves reparented `WBP_Multiplayer` and `UDS2LobbyWidget` construct cleanly without null root widgets or crashes.

Also verified by compilation: `DS2Editor` (`Win64 Development`) and `DS2` Game target (`DS2.exe`, `Win64 Development`) compile and link cleanly.

### 7.2 What Those Tests Do **Not** Prove
All 6 automation tests run inside **one single local process** with simulated controllers calling server functions directly. They **do not** prove:
- Real network serialization over `NetDriverEOS` P2P sockets.
- EOS Account Portal authentication with real Epic accounts.
- `ClientTravel` / `ServerTravel` / `SeamlessTravel` across two separate processes.
- `BP_MainDriftController` driving physics, input, and tire/powertrain replication between real peers.
- Packaging and cooking on Windows or Android (`DS2-arm64.apk`).

### 7.3 Runtime Tests Still Needed (See `Docs/DS2_TEST_PLAN.md`)
To verify the full game end-to-end, you still need to run live multi-account tests (two packaged Development builds signed into **two distinct Epic Games accounts**):
1. EOS login on both accounts, Lobby creation, Lobby search (`FindSessions`), and EOS P2P join (`NetDriverEOS` verified in logs).
2. Two players selecting different cars in the Garage, verifying both 3D car previews and nameplates match in `LobbyMap`, and confirming cars cannot be swapped inside the lobby.
3. Readiness replication, host-only track switching (and verifying clients cannot click or trigger track changes), and authoritative Start Race validation.
4. Live `SeamlessTravel` into both `MainMap` and `CompactDriftCircuit`, confirming each player spawns in and possesses their exact DriftMaster car with working controls, `WBP_Gauge`, and smooth remote car movement replication.
5. Client leaving lobby, Host leaving lobby/race, unexpected disconnection cleanup, and returning to `/Game/MYMAP` to pick a different car.
6. Windows-to-Windows and Windows ↔ Android packaged cross-platform verification.
