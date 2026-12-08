# Drift Syndicate 2 (DS2) — Multiplayer Test Plan & Verification Status

## 1. Automated Verification Executed in This Session

The following automated tests in `Source/DS2/DS2MultiplayerTests.cpp` were executed via `UnrealEditor-Cmd.exe` (`-ExecCmds="Automation RunTests DS2.;Quit"`) after the final code and asset edits, all passing (`EXIT CODE: 0`):

| Automation Test | What Was Verified | Result |
|---|---|---|
| `DS2.Catalog.Validation` | All 4 DriftMaster vehicle IDs (`drift`, `gt`, `offroad`, `tuner`) resolve to valid `APawn` subclasses; arbitrary IDs rejected; `main_circuit` & `compact_circuit` exist via `FPackageName::DoesPackageExist`; invalid tracks rejected. | **PASS** |
| `DS2.Online.VehiclePersistenceAndLocking` | `UDS2OnlineSubsystem::SetSelectedVehicleId` validates against catalog, rejects `/Game/Hack/Car`, persists valid selection; `ADS2PlayerState::AuthSetInitialVehicle` locks vehicle immutably. | **PASS** |
| `DS2.Lobby.AuthorityAndSecurity` | Server rejects locked-vehicle change attempt (`tuner -> drift`), rejects non-host track change, rejects invalid track from host, accepts valid host track change, and gates `CanStartRace` on all players being ready. | **PASS** |
| `DS2.Preview.NonDriveableShowroom` | `ADS2VehiclePreviewActor` loads body + 4 wheel `UStaticMesh` assets for all 4 vehicles with `bReplicates=false`, `IsSimulatingPhysics()=false`, `NoCollision`. | **PASS** |
| `DS2.Race.VehicleResolutionAndGrid` | `ADS2RaceGameMode::GetDefaultPawnClassForController` resolves `BP_GTDemo_C` and `BP_OffroadDemo_C` from `ADS2PlayerState::SelectedVehicleId` and assigns distinct `PlayerStart` grid slots. | **PASS** |
| `DS2.Widgets.BuildAndConstruct` | Reparented `/Game/DriftMaster/Blueprints/Hud/WBP_Multiplayer` (`UDS2MultiplayerWidget`) and `UDS2LobbyWidget` construct cleanly with non-null `RootWidget`. | **PASS** |

---

## 2. Full 20-Point End-to-End Multiplayer Test Plan (Manual / Multi-Device)

> **Prerequisite**: Package or launch two Development instances signed into **two distinct Epic Games accounts** (never reuse one account across host and client). Confirm logs show `OnlineSubsystemEOS` and `NetDriverEOS`.

| # | Scenario | Steps | Expected Result | Status |
|---|---|---|---|---|
| 1 | **EOS Login** | Launch DS2 (`/Game/MYMAP`), click **Login to EOS**, complete Account Portal login. | `OnEOSLoginComplete(true)` fires; EOS nickname shown; **Play Multiplayer** unlocks. | Pending live Epic login |
| 2 | **Hosting a Lobby** | Enter Multiplayer Garage → select car → **Lock Selection & Continue** → set Max Players → **Create Lobby**. | EOS Lobby session created; host travels to `/Game/Maps/LobbyMap?listen`; `NetDriverEOS` listens; host car preview spawns on Pad 1 with `[HOST]`. | Pending live EOS test |
| 3 | **Finding & Joining a Lobby** | On Client, login to EOS → select car in Garage → **Search Available Lobbies** → click **Join**. | `FindSessions` lists host lobby with Host Name, Track, Capacity (`1/8`), State (`Lobby`); client travels over EOS P2P into `/Game/Maps/LobbyMap`. | Pending live EOS test |
| 4 | **Different Vehicles Selected Pre-Join** | Host selects `GT Racer` (`gt`); Client selects `Street Tuner` (`tuner`) before joining. | Both players enter lobby with their chosen `VehicleId` locked on server `ADS2PlayerState`. | Automated logic PASS; live P2P pending |
| 5 | **Vehicle Locked After Joining** | Inspect Lobby UI on both Host and Client; attempt any vehicle change or call `ServerSubmitInitialProfile` with another ID. | UI offers no car switcher in lobby; server rejects RPC change and retains original locked car. | Automated logic PASS; live P2P pending |
| 6 | **3D Car Previews Match** | Observe center 3D showroom in `/Game/Maps/LobbyMap` on both Host and Client. | Both see `SM_GTDemo` on Host pad and `SM_DemoTuner` on Client pad with matching nameplates; zero physics/driving in lobby. | Automated actor PASS; live P2P pending |
| 7 | **Readiness Replication** | Client clicks **Ready Up**, then **Cancel Ready**, then **Ready Up**; Host clicks **Ready Up**. | Nameplate & roster update in real time (`NOT READY` ↔ `READY`) on both Host and Client; Host **Start Race** enables only when all are ready. | Automated logic PASS; live P2P pending |
| 8 | **Host-Only Track Selection** | Host switches between `Drift Master Circuit` and `Compact Drift Arena`. | Track header & active highlight update for all players; EOS session metadata updates. | Automated logic PASS; live P2P pending |
| 9 | **Reject Unauthorized Track Changes** | Verify non-host track buttons are disabled; test `ServerSelectTrack` RPC from non-host. | Server rejects non-host request (`Only the lobby host can change the track`) and leaves track unchanged. | Automated logic PASS; live P2P pending |
| 10 | **Race Start Validation** | Host attempts **Start Race** while Client is `NOT READY`, then after both are `READY`. | Server blocks start while unready; approves once all vehicles, readiness, and map existence validate. | Automated logic PASS; live P2P pending |
| 11 | **Server Travel to Selected Map** | Host starts race on `Compact Drift Arena`, then repeat on `Drift Master Circuit`. | `ADS2LobbyGameMode` initiates seamless `ServerTravel` via `/Game/Maps/TransitionMap`; both Host and Client load the exact chosen map without dropping EOS P2P. | Pending live EOS test |
| 12 | **DriftMaster Vehicle Spawning** | Inspect spawned cars on the grid after travel. | Server spawns `BP_GTDemo` for Host and `BP_TunerDemo` for Client on distinct `Multiplayer Grid` `PlayerStart`s. | Automated resolution PASS; live spawn pending |
| 13 | **Vehicle Possession** | Attempt steering/throttle on Host and Client. | Each player possesses and controls only their own DriftMaster vehicle; `WBP_Gauge` HUD and `BP_InputMapping` activate cleanly. | Pending live EOS test |
| 14 | **Vehicle Movement Replication** | Drive, drift, handbrake, and rev engines on both Host and Client. | Smooth movement replication, steering/wheel visual updates, tire smoke/skid presentation, and powertrain brake lights observed on remote peer. | Pending live EOS test |
| 15 | **Player Leaving Lobby** | Client clicks **Leave Lobby** while Host stays. | Client's EOS session destroys and returns to `/Game/MYMAP`; Host's lobby roster and 3D showroom pad immediately clean up the departed car. | Pending live EOS test |
| 16 | **Host Leaving Lobby / Race** | Host clicks **Leave Lobby** or presses `M` → **Leave Session & Return to Main Menu** while Client is connected. | Host destroys EOS session; Client detects network/session loss (`HandleNetworkFailure`) and returns cleanly to `/Game/MYMAP`. | Pending live EOS test |
| 17 | **Unexpected Disconnection** | Force-close Client process or disable network mid-lobby / mid-race. | Server `Logout` removes disconnected player, cleans up lobby pad, updates readiness/capacity; Client recovers cleanly if restarted. | Pending live EOS test |
| 18 | **Returning to Main Menu** | After leaving session, login/re-enter Garage and select a different car, then host/join again. | Player can freely switch cars in Garage again and start a fresh lobby without stale state or NetDriver errors. | Pending live EOS test |
| 19 | **Windows-to-Windows Testing** | Package Win64 Development builds; run across two Windows PCs (or two Epic accounts) on EOS. | Full end-to-end flow succeeds over `NetDriverEOS` P2P. | Pending multi-machine run |
| 20 | **Windows-to-Android Testing** | Package Android ASTC APK (`Build/Android`) and Win64 Development; test Windows host ↔ Android client and Android host ↔ Windows client. | Full end-to-end flow succeeds cross-platform; touch/UI buttons work on mobile; all 5 cooked maps load cleanly. | Pending Android device run |
