# Drift Syndicate 2 (DS2) — Complete Multiplayer Racing Architecture

## 1. Executive Summary

This document captures the audit of the existing Drift Syndicate 2 (DS2) Unreal Engine 5.8.4 codebase and defines the integrated multiplayer racing architecture built on:
- **Native EOS Transport**: `OnlineSubsystemEOS` + `SocketSubsystemEOS` (`NetDriverEOS`) managed through `UDS2OnlineSubsystem`.
- **DS2 Multiplayer Gameplay Layer (C++ + UMG)**: Server-authoritative vehicle catalog, track catalog, multiplayer garage, 3D lobby showcase, host-controlled track selection, seamless race travel, and DriftMaster race spawning.
- **DriftMaster Vehicle Framework (Preserved)**: Existing `BP_MainDriftController` physics, suspension (`BP_SuspensionComp`), input RPCs, replicated presentation vectors, and car Blueprints (`BP_DriftDemo`, `BP_GTDemo`, `BP_OffroadDemo`, `BP_TunerDemo`).

---

## 2. Project & DriftMaster Audit (Current State)

### 2.1 Engine & Build Configuration
- **Engine Version**: Unreal Engine 5.8.4 (`DS2.uproject` `"EngineAssociation": "5.8"`).
- **C++ Module (`Source/DS2/DS2.Build.cs`)**:
  - `PublicDependencyModuleNames`: `Core`, `CoreUObject`, `Engine`, `EngineSettings`, `InputCore`, `OnlineSubsystem`, `OnlineSubsystemUtils`, `OnlineSubsystemEOS`.
- **Enabled Online Plugins (`DS2.uproject`)**:
  - `OnlineSubsystemEOS`: Enabled
  - `SocketSubsystemEOS`: Enabled
  - `EOSIntegrationKit`: Disabled (must remain disabled)
  - `OnlineServicesEOS` / `OnlineServicesEOSGS` / `EOSVoiceChat` / `EOSOverlayInputProvider`: Disabled
- **INI Configuration**:
  - `Config/DefaultEngine.ini`: Sets `DefaultPlatformService=EOS`, `[OnlineSubsystemEOS] bEnabled=true`, `EOSSettings` (`bUseEAS=True`, `bUseEOSConnect=True`, `DefaultArtifactName=DS2`), and `NetDriverDefinitions` for `GameNetDriver` and `BeaconNetDriver` using `/Script/SocketSubsystemEOS.NetDriverEOS` with fallback `/Script/OnlineSubsystemUtils.IpNetDriver`.
  - `Config/DefaultEngine.ini` **Gap**: `[/Script/EngineSettings.GameMapsSettings]` does not configure `GameDefaultMap`, `TransitionMap`, `ServerDefaultMap`, or `GameInstanceClass`.
  - `Config/DefaultGame.ini`: Configures `[DS2Online] MainMenuMapPath=/Game/MYMAP`.

### 2.2 Existing C++ Online Layer (`UDS2OnlineSubsystem`)
- **Location**: `Source/DS2/DS2OnlineSubsystem.h`, `Source/DS2/DS2OnlineSubsystem.cpp` (`UGameInstanceSubsystem`).
- **Implemented Capabilities**:
  - EOS availability check (`IsEOSSubsystemAvailable`, `GetOnlineSystemStatus`).
  - Account Portal login/logout (`LoginToEOS`, `LogoutFromEOS`, `IsEOSLoggedIn`, `GetEOSPlayerID`) with `OnEOSLoginComplete` / `OnEOSLogoutComplete`.
  - Lobby-backed EOS session creation (`HostSession(MapPath, MaxPlayers)` using `bUseLobbiesIfAvailable=true`, `bUsesPresence=true`, `SEARCH_KEYWORDS="DS2"`, `SETTING_MAPNAME`).
  - Session discovery (`FindSessions(MaxResults)`) returning `TArray<FDS2SessionInfo>`.
  - Joining via resolved EOS P2P connect string (`JoinSessionByIndex(SearchResultIndex)` -> `ClientTravel(ConnectString, TRAVEL_Absolute)`).
  - Session cleanup and menu return (`LeaveSession`, `ReturnToMainMenu`).
  - Engine failure & post-load hooks (`OnNetworkFailure`, `OnTravelFailure`, `PostLoadMapWithWorld`).
- **Gaps**:
  - `HostSession` immediately server-travels to the race map instead of entering a multiplayer lobby.
  - No persistent player-selected `VehicleId` stored across Garage → Host/Join → Lobby → Race transitions.
  - No session metadata updates (`UpdateSession`) when the host selects a track or starts the race.
  - No server-side authoritative map of validated player vehicle selections across seamless travel.

### 2.3 Existing Blueprint & UI Layer
- **`/Game/DriftMaster/Blueprints/Multiplayer/BP_DriftNetworkSession`** (inherits `UGameInstance`):
  - Holds `ConnectionMessage` (`FString`) and `NeedsConnectionMenu` (`bool`).
  - Overrides `HandleNetworkError` and `HandleTravelError` to flag `NeedsConnectionMenu = true`.
- **`/Game/DriftMaster/Blueprints/Hud/WBP_Multiplayer`** (inherits `UUserWidget`):
  - Visual style: Centered dark slate `Panel` (`RGBA 0.025, 0.035, 0.045, 0.98`) inside `Layout` (`CanvasPanel`), vertical stack `Controls` with `Heading`, `HostAddress` (`EditableTextBox`), `HostRace`, `JoinRace`, `SoloRace`, `CloseMenu` buttons (`BackgroundColor 0.12, 0.19, 0.24, 1.0`), and amber `ConnectionStatus` text (`1.0, 0.73, 0.44, 1.0`).
  - **Gap**: Button handlers still execute legacy LAN `OpenLevel` calls (`127.0.0.1`, `/Game/DriftMaster/Maps/MainMap?listen`) instead of `UDS2OnlineSubsystem`. No EOS login controls, garage vehicle selection, session search list, lobby roster/readiness, or host track selection exist.

### 2.4 Existing DriftMaster Framework (`Content/DriftMaster/`)
DriftMaster is implemented as Blueprints and assets under `/Game/DriftMaster/` (no C++ plugin module):
- **`/Game/DriftMaster/Blueprints/BP_MainDriftController`** (inherits `APawn`, `bReplicates=true`, `bReplicateMovement=true`):
  - Components: `MainBody` (`StaticMeshComponent`, physics body), `SpringArm`, `Camera`, `Arrow`, `W_FL`/`W_FR`/`W_RL`/`W_RR` (`BP_SuspensionComp`), `WheelFL`/`WheelFR`/`WheelRL`/`WheelRR` (`StaticMeshComponent`), audio (`Engine_Sound`, `BP_SkidSound`, `MS_TurboWhistle`), Niagara FX (`P_SmokeParticle`, `P_SmokeParticle1`, `P_SkidMarks`, `P_SkidMarks1`), `Mesh_MuzzFlash`.
  - Initialization (`UserConstructionScript` + `BeginPlay`): Reads `CarList` (`TArray<FBP_Car_List>`), matches `LeftChop(ClassDisplayName, 2)` to populate `Car Specs` (`BP_CarSpecs`), wheel meshes, audio waves, gearing, and physics parameters.
  - Client/Server Drive Replication: Local client sends `ServerDriveInput` / `ServerDriveEdge` RPCs (`AcceptDriverInput`); server simulates vehicle physics (`Tick Acceleration`, `UpdateRoadForces`, `ApplyTireForces`) and replicates movement plus `DriverPresentation`, `TirePresentation`, `PowertrainPresentation`, and `CompactCourse`.
  - Local HUD & Input: On `Tick` (`IsPlayerControlled && IsLocallyControlled && !LocalDriverReady`), spawns `WBP_Gauge`, binds `BP_InputMapping` (`Input_Acceleration`, `Input_Turning`, `Input_HandBrake`), and checks `NeedsConnectionMenu`. Pressing `M` calls `OpenMultiplayerMenu()` (`WBP_Multiplayer`).
  - Vehicle Replacement (`ServerChooseCar`): Hardcoded 1–4 switch spawning `BP_DriftDemo`, `BP_GTDemo`, `BP_OffroadDemo`, `BP_TunerDemo` on the server.
- **Available Driveable Vehicles** (verified in `CarList` and child Blueprints):
  1. `BP_DriftDemo` (`SM_DriftDemoCar` + `SM_WheelM`)
  2. `BP_GTDemo` (`SM_GTDemo` + `SM_WheelM`, wheel scale `0.9`)
  3. `BP_OffroadDemo` (`SM_OffroadDemo` + `SM_OffroadDemoWheel`)
  4. `BP_TunerDemo` (`SM_DemoTuner` + `SM_WheelM`, camber roll `±10°` front / `±5°` rear, `NS_TunerTailTrail`)
  5. (`BP_AI_DriftDemo` — AI opponent, `IsAI?=true`, not player-selectable)
- **`/Game/DriftMaster/Blueprints/BP_DriftGameMode`** (inherits `AGameModeBase`):
  - `DefaultPawnClass = BP_TunerDemo_C`, `PlayerControllerClass = APlayerController`, `PlayerStateClass = APlayerState`, `GameStateClass = AGameStateBase`, `bUseSeamlessTravel = false`.
  - Overrides `ChoosePlayerStart` to select the `PlayerStart` with greatest squared distance from existing `APawn` actors.

### 2.5 Existing Maps
- **`/Game/MYMAP`**: Configured as `MainMenuMapPath`. Currently uses `BP_DriftGameMode` (which spawns a driving `BP_TunerDemo` on an empty landscape with 2 `PlayerStart`s).
- **`/Game/DriftMaster/Maps/MainMap`**: Main DriftMaster track with 8 `PlayerStart` actors (`Multiplayer Grid 1`–`8`), `BP_AI_TrackSpline`, `BP_DemoCourseSwitch` (Compact Drift Circuit area), and demo/AI cars. Uses `BP_DriftGameMode`.

---

## 3. Target Multiplayer Architecture

### 3.1 End-to-End Player Flow
```
Launch (/Game/MYMAP, ADS2MenuGameMode)
  └─> Main Menu UI (WBP_Multiplayer / Menu Hub)
        ├─> EOS Account Portal Login (UDS2OnlineSubsystem::LoginToEOS)
        ├─> Solo Play ──> /Game/DriftMaster/Maps/MainMap (ADS2RaceGameMode)
        └─> Play Multiplayer
              └─> Multiplayer Garage (Live 3D ADS2VehiclePreviewActor)
                    └─> Select VehicleId (validated against UDS2VehicleCatalog)
                          ├─> Host Lobby ──> Create EOS Session + ServerTravel(/Game/Maps/LobbyMap?listen)
                          └─> Find & Join Lobby ──> ClientTravel(EOS ConnectString?VehicleId=...)
                                └─> Multiplayer Lobby (/Game/Maps/LobbyMap, ADS2LobbyGameMode)
                                      ├─ VehicleId LOCKED on join (server-validated & immutable)
                                      ├─ 8-Pad 3D Showroom (local ADS2VehiclePreviewActor per player)
                                      ├─ Ready / Not Ready toggle (ServerSetReady)
                                      ├─ Host Track Selection (ServerSelectTrack -> UDS2TrackCatalog)
                                      └─ Host Start Race (ServerStartRace)
                                            ├─ Validate host, players, vehicles, readiness, track
                                            └─ Seamless ServerTravel(/Game/Maps/<Track>?listen)
                                                  └─> Race World (ADS2RaceGameMode)
                                                        ├─ Server spawns each player's locked DriftMaster Pawn
                                                        ├─ Server assigns grid PlayerStart & possesses Pawn
                                                        └─ BP_MainDriftController drives physics & replication
```

### 3.2 Layer Responsibilities

#### A. EOS Online Layer (`UDS2OnlineSubsystem`)
- Retains ownership of EOS authentication, lobby session lifecycle (`CreateSession`, `FindSessions`, `JoinSession`, `UpdateSession`, `DestroySession`), P2P travel URLs, and failure handling.
- Stores the local player's committed `SelectedVehicleId` (`FName`) before Host/Join, appending `?VehicleId=<Id>` to travel URLs.
- Exposes `HostLobbySession(MaxPlayers)`, `UpdateLobbySessionMetadata(TrackName, LobbyPhase, NumPlayers)`, `InitiateRaceTravel(TrackAssetPath)`, and `LeaveSession` / `ReturnToMainMenu`.
- Server-side authoritative cache (`TMap<FString, FName>` keyed by `UniqueNetId` / `PlayerId`) preserves validated vehicle selections as a secondary backup alongside `ADS2PlayerState::CopyProperties`.

#### B. Vehicle & Track Catalogs (`UDS2CatalogSubsystem`, `UDS2VehicleCatalog`, `UDS2TrackCatalog`)
- **`UDS2VehicleCatalog` (`UPrimaryDataAsset`)** + **`FDS2VehicleDefinition`**:
  - `VehicleId` (`FName`: `drift`, `gt`, `offroad`, `tuner`)
  - `DisplayName`, `Category`, `Description`
  - Performance summary fields for Garage/Lobby UI (`TopSpeedKMH`, `Acceleration`, `SteeringPower`, `Traction`, `Gears`, `bHasTurbo`, `bBackFire`, `bGripMode`)
  - Preview assets: `BodyMesh` (`TSoftObjectPtr<UStaticMesh>`), `WheelMesh`, per-wheel relative locations/rotations/scales matching the exact DriftMaster Blueprints
  - Authoritative driveable class: `DriveablePawnClass` (`TSoftClassPtr<APawn>`)
- **`UDS2TrackCatalog` (`UPrimaryDataAsset`)** + **`FDS2TrackDefinition`**:
  - `TrackId` (`FName`: `main_circuit`, `compact_circuit`)
  - `DisplayName`, `Description`, `RecommendedPlayers`
  - `MapAsset` (`TSoftObjectPtr<UWorld>`) + validated package path (`/Game/DriftMaster/Maps/MainMap`, `/Game/Maps/CompactDriftCircuit`)
- **`UDS2CatalogSubsystem` (`UGameInstanceSubsystem`)**:
  - Loads default project catalogs (with built-in C++ fallback definitions matching DS2's verified asset paths if a DataAsset is not yet assigned), validates `VehicleId` and `TrackId`, and verifies track package existence via `FPackageName::DoesPackageExist`.

#### C. Non-Driveable Vehicle Preview (`ADS2VehiclePreviewActor`)
- Lightweight `AActor` (`bReplicates = false`, `PrimaryActorTick.bCanEverTick = false` unless turntable spin enabled in Garage).
- Composed solely of a root `USceneComponent`, `BodyMeshComponent`, and 4 wheel `UStaticMeshComponent`s (`WheelFL`, `WheelFR`, `WheelRL`, `WheelRR`) with zero physics simulation, zero collision, zero audio/Niagara, and zero controller input.
- Reused in both the **Multiplayer Garage** (`/Game/MYMAP`) and the **Multiplayer Lobby** (`/Game/Maps/LobbyMap`).

#### D. Menu & Garage Layer (`/Game/MYMAP`)
- **`ADS2MenuGameMode`**: `DefaultPawnClass = nullptr`, `PlayerControllerClass = ADS2MenuPlayerController`.
- **`ADS2GarageShowroom`**: Placed actor in `MYMAP` holding a preview anchor transform and showcase camera; spawns/updates a single local `ADS2VehiclePreviewActor` when the player cycles cars in the Garage UI.
- **`ADS2MenuPlayerController`**: Sets up menu camera, spawns/displays `WBP_Multiplayer`, binds `UDS2OnlineSubsystem` events.

#### E. Multiplayer Lobby Layer (`/Game/Maps/LobbyMap`)
- **`ADS2PlayerState` (`APlayerState`)**:
  - Shared across Lobby and Race so `CopyProperties()` carries player state cleanly through seamless travel.
  - Replicated fields: `SelectedVehicleId` (`FName`), `bVehicleLocked` (`bool`), `bIsReady` (`bool`), `bIsHost` (`bool`), `LobbySlotIndex` (`int32`), `PlayerIdString` (`FString`).
  - Fires `OnPlayerStateUpdated` delegates locally on clients (`OnRep_*`) so UI and the 3D Lobby Showroom stay synchronized.
- **`ADS2LobbyGameState` (`AGameStateBase`)**:
  - Replicated fields: `SelectedTrackId` (`FName`), `LobbyPhase` (`EDS2LobbyPhase`), `MaxLobbyPlayers` (`int32`), `StatusMessage` (`FString`), `bAllPlayersReady` (`bool`).
  - Fires `OnLobbyStateChanged` delegate for UI updates.
- **`ADS2LobbyGameMode` (`AGameModeBase`)**:
  - `bUseSeamlessTravel = true`, `DefaultPawnClass = nullptr`, `GameStateClass = ADS2LobbyGameState`, `PlayerStateClass = ADS2PlayerState`, `PlayerControllerClass = ADS2LobbyPlayerController`.
  - **Server Authority & Security**:
    - `PreLogin`: Rejects connections if lobby is full, already `InRace`, or supplies a non-empty invalid `VehicleId`.
    - `InitNewPlayer` / `PostLogin`: Assigns `LobbySlotIndex` (`0..7`), identifies Host (`IsNetMode(NM_ListenServer)` local controller or first registered player), validates and locks `SelectedVehicleId` (`bVehicleLocked = true`), updates EOS session player count.
    - `Logout`: Cleans up slot, clears readiness, handles host departure gracefully.
    - `HandleSubmitInitialVehicle` (called once if URL lacked `VehicleId`): Rejects if `bVehicleLocked` is already `true` or `VehicleId` is not in `UDS2VehicleCatalog`.
    - `HandleSetReady(PC, bReady)`: Server-validated readiness toggle.
    - `HandleSelectTrack(PC, TrackId)`: Verifies `PS->IsHost()` and `UDS2CatalogSubsystem::IsValidTrackId(TrackId)` + `DoesPackageExist`. Rejects any non-host request.
    - `HandleStartRace(PC)`: Verifies `PS->IsHost()`, non-empty player list, all players have valid locked `SelectedVehicleId`, all non-host players (or all players per lobby rule) are ready, and `SelectedTrackId` resolves to an existing map. Sets `LobbyPhase = StartingRace`, updates EOS session metadata, and executes `GetWorld()->ServerTravel(TrackPath + TEXT("?game=/Script/DS2.DS2RaceGameMode?listen"))`.
- **`ADS2LobbyShowroomManager`**:
  - Placed in `LobbyMap` (client-side visual coordinator).
  - Observes `ADS2LobbyGameState::PlayerArray` and spawns/destroys local `ADS2VehiclePreviewActor` instances at 8 fixed showroom pads, plus floating player name / host / ready / car labels.

#### F. Race Layer (`ADS2RaceGameMode`, `ADS2RaceGameState`, `ADS2RacePlayerController`)
- **`ADS2RaceGameMode` (`AGameModeBase`)**:
  - `bUseSeamlessTravel = true`, `GameStateClass = ADS2RaceGameState`, `PlayerStateClass = ADS2PlayerState`, `PlayerControllerClass = ADS2RacePlayerController`.
  - `GetDefaultPawnClassForController_Implementation(AController*)`: Reads `ADS2PlayerState::GetSelectedVehicleId()` (or solo selection from `UDS2OnlineSubsystem` in standalone/single-player), validates against `UDS2VehicleCatalog`, and returns the exact DriftMaster Pawn class (`BP_DriftDemo_C`, `BP_GTDemo_C`, `BP_OffroadDemo_C`, or `BP_TunerDemo_C`).
  - `ChoosePlayerStart_Implementation(AController*)`: Assigns deterministic grid `PlayerStart`s (`Multiplayer Grid 1`..`8` by `LobbySlotIndex`), falling back to clearance-based selection (preserving `BP_DriftGameMode` behavior).
  - `HandleSeamlessTravelPlayer` / `PostSeamlessTravel`: Ensures every traveling player from Lobby spawns and possesses their server-spawned DriftMaster vehicle cleanly.
- **`ADS2RaceGameState` (`AGameStateBase`)**:
  - Replicates `ActiveTrackId`, `RacePhase` (`WaitingForPlayers`, `Countdown`, `Racing`, `Finished`), `CountdownSecondsRemaining`.
- **`ADS2RacePlayerController` (`APlayerController`)**:
  - Restores `FInputModeGameOnly` after seamless travel from Lobby UI, handles `ReturnToMainMenu` / `LeaveSession` pause action, and never overrides DriftMaster vehicle input RPCs (`BP_MainDriftController` owns driving input).

---

## 4. Security & Validation Matrix

| Action | Client Capability | Server Authority & Enforcement |
|---|---|---|
| Vehicle Class Spawning | Selects `FName VehicleId` in Garage before join | Server maps `VehicleId` via `UDS2VehicleCatalog`; arbitrary asset/class paths are impossible |
| Changing Vehicle in Lobby | Disabled in UI | `ServerSubmitInitialVehicleId` rejects any call once `bVehicleLocked == true` |
| Changing Another Player's Car | None | Server RPC operates strictly on `OwningPlayer->PlayerState` |
| Track Selection | Host UI enabled; client UI read-only | `ServerSelectTrack` rejects non-host `PlayerState` and validates `TrackId` + `DoesPackageExist` |
| Race Start | Host button enabled when valid | `ServerStartRace` verifies Host identity, all players' locked vehicles, readiness, and valid map |
| Vehicle Possession | Receives server-possessed pawn | Only `ADS2RaceGameMode` spawns & calls `Possess` per controller; no client-to-arbitrary-pawn possession RPC |
| Credentials & Secrets | Local `DefaultEngine.ini` only | Never logged, exposed in UI, or committed to Git |

---

## 5. Travel & Session Preservation Strategy (UE 5.8.4 + EOS)
1. **Create Session -> Lobby**: `HostLobbySession` creates EOS Lobby session -> `ServerTravel("/Game/Maps/LobbyMap?listen")` initializes `NetDriverEOS` listen server.
2. **Client Join -> Lobby**: `JoinSessionByIndex` resolves `EOS:<PUID>:...` -> appends `?VehicleId=<Id>` -> `ClientTravel(URL, TRAVEL_Absolute)` connects via EOS P2P.
3. **Lobby -> Race**: `ADS2LobbyGameMode::bUseSeamlessTravel = true` with `TransitionMap=/Game/Maps/TransitionMap` executes `World->ServerTravel(RaceMap + "?game=/Script/DS2.DS2RaceGameMode?listen")`. `NetDriverEOS` and all client `UNetConnectionEOS` connections remain intact without reconnecting EOS P2P sockets, while `ADS2PlayerState::CopyProperties` preserves `SelectedVehicleId`, `bIsHost`, `LobbySlotIndex`, and `PlayerName`.
4. **Leave / Return to Menu**: `UDS2OnlineSubsystem::ReturnToMainMenu()` destroys `DS2GameSession` (closing `NetDriverEOS`) and travels cleanly back to `/Game/MYMAP`.
