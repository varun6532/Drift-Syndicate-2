# DS2 — Editor steps for Milestone 1

These are the parts the assistant cannot do from outside the Unreal Editor. Each is small.

## 0. Before anything
```
git add -A && git commit -m "checkpoint before milestone 1"   (do this BEFORE copying the new files if you can)
```
Then build `DS2Editor Win64 Development` in Rider/VS. Paste any compile errors back to Claude.
Check: `git status` must NOT list `Config/Windows/WindowsEngine.ini` or `Config/Android/AndroidEngine.ini`.

## 1. Block DriftMaster's course-teleport (and car-swap) on the server
Car swapping (keys 1–4) is already reverted by C++ (`EnforceLockedVehicle`). The course teleport (key 5) can only be stopped inside the Blueprint:
1. Open `BP_MainDriftController` → Event Graph.
2. Find **Event ServerChangeCourse**. Between it and `MoveDriverToCourse`, add **Branch**; condition = **Are DS2 Race Rules Active** (search "DS2 Race Rules"), wire the **False** pin to `MoveDriverToCourse`.
3. Do the same on **Event ServerChooseCar** (False → the existing Switch). This stops the swap before it happens instead of reverting it.
4. Compile + Save. Solo DriftMaster/LAN on MainMap via BP_DriftGameMode is unaffected (node returns false there).

## 2. Race route in a track map (CompactDriftCircuit first)
1. Place Actors → search **DS2 Race Checkpoint**. Place one across the start/finish line: `Checkpoint Index = 0`, arrow pointing in race direction.
2. Place more gates around the lap in order: 1, 2, 3 … (at least 4 total recommended; minimum 2). Scale the box so it spans the whole road width.
3. The grid PlayerStarts must sit **just past** gate 0. Set each PlayerStart's **Player Start Tag** to `Grid1` … `Grid8`.
4. In `DA_TrackCatalog` set **Default Laps** per track.
A map with no gates runs as **Free Drive** (no laps/positions shown — nothing is faked).
For MainMap, first diff it (`git diff --stat -- Content/DriftMaster/Maps/MainMap.umap`) and tell Claude what changed before placing gates.

## 3. Widget Blueprints (Content/DS2/UI)
Create with **Right-click → User Interface → Widget Blueprint → Pick parent class**:

| Asset | Parent class |
|---|---|
| `WBP_DS2_DriveHUD` | DS2DriveHudWidget |
| `WBP_DS2_Pause` | DS2PauseMenuWidget |
| `WBP_DS2_Results` | DS2ResultsWidget |

Names/paths must match `Config/DefaultGame.ini` → `[/Script/DS2.DS2RacePlayerController]`.

Nodes available in their graphs (all real data):
- Speed: `Get Speed Kmh`; RPM bar: `Get RPM Alpha`; gear: `Get Gear Label`.
- Race: `Get Race State` → `Get Race Phase`, `Get Countdown Remaining`, `Get Race Elapsed Seconds`, `Get Total Laps`, `Get Results Remaining`.
- Me: `Get Local DS2 Player State` → `Get Current Lap`, `Get Race Position`, `Get Drift Score`, `Get Pending Drift Points`, `Get Drift Multiplier`, `Get Drift Combo`, `Is Drifting`, `Get Best Lap Seconds`; plus `Get Current Lap Seconds`.
- Leaderboard / results: `Build Standings` (array of rows). Formatting: `Format Race Time`, `Format Ordinal`.
- Events to implement for animation: `On Local Drift Event`, `On Race Phase Changed`, `On Local Lap Completed`, `On Wrong Way Changed`.
- Pause buttons: `Resume`, `Leave To Main Menu`; info: `Is Local Host`, `Get Ping Ms`.

Claude will specify the exact layout/visual spec for each once the build is green; build the empty assets now so the runtime test can confirm they load.

## 4. Two-account local test (Developer Auth Tool)
1. Run `DevAuthTool.exe` from the EOS SDK (`SDK/Tools`), port 6300. Log in two Epic accounts, credential names e.g. `Host` and `Guest`.
2. Launch two instances:
```
"<UE>\Engine\Binaries\Win64\UnrealEditor.exe" "<path>\DS2.uproject" -game -log -windowed -ResX=1280 -ResY=720 -DS2DevAuth=Host
"<UE>\Engine\Binaries\Win64\UnrealEditor.exe" "<path>\DS2.uproject" -game -log -windowed -ResX=1280 -ResY=720 -DS2DevAuth=Guest
```
3. Follow `Docs/DS2_TEST_PLAN.md`; send Claude both logs (`Saved/Logs`).
