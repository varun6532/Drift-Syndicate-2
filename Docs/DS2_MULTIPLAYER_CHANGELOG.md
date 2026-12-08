# DS2 Multiplayer Changelog

## 2026-12-08: Economy and persistent player save, Phase 1

Status:
- compiled
- 23/23 DS2 automation tests pass
- restart persistence verified across 7 standalone launches
- guest (Device ID) online login NOT working yet (engine plugin limitation, see `Docs/DS2_ECONOMY.md`)

- **Credits economy.** 3,000 CR and the free Apex TYAE8 on a new profile; every other car locked.
  - Prices live in `DA_VehicleCatalog`: EB Collector 6k, Opamp 12k, Toxec 20k, Kerosene 32k, 7MKS 50k.
  - All six cars are retuned to a drift ladder (240→270 km/h, grip mode off), in the catalog and in each car BP's `cars List`.
- **`UDS2PlayerProfileSubsystem` + `UDS2PlayerSaveGame`.** Versioned save; it writes after every purchase, reward, selection and name change.
  - Each file has a CRC32 footer, plus a backup copy.
  - Corrupt saves are backed up, never fed to the engine deserializer (that crashed in testing).
- **Rewards API `AwardRaceCredits`.** Paid by event and difficulty from `UDS2EconomySettings`, with a first-clear bonus.
  - Each race instance is paid once. Only finished offline races pay.
  - Circuit races report it from `ADS2RaceGameMode::EndRace`, and the results screen shows "+X CR · BALANCE Y CR".
- **Garage.**
  - Owned cars: OWNED / SELECTED.
  - Locked cars: price, LOCKED tag, BUY CAR → CONFIRM PURCHASE, and a shortfall message.
  - Only ownable cars are listed, in price order.
- **Main menu.**
  - Credits and driver name shown top right.
  - First-launch driver-name prompt (`WBP_NameEntry`); the name is saved and used as the online nickname.
  - PLAY AS GUEST button visible.
- **Multiplayer.** Only owned cars are offered. The host rejects demo and unknown car ids. Ownership is local (not cheat-proof; documented).
- **Guest login.** EOS Connect Device ID login reaches a real Product User. UE's OnlineSubsystemEOS then refuses its own Connect login (null UserLoginInfo), which fails safely with CONNECTION ERROR.
- **Fixes found while testing:**
  - The TRT MontBroz font has no digits. Name, hint, error, status, card car-name and price texts moved to Roboto or Anton.
  - The name box now receives focus on open.
- **Dev only (stripped from Shipping):** `DS2.Profile.Dump/Buy/Select`, `-DS2ProfileSlot=`, `-DS2AutopilotRewards`.

## 2026-12-08 — Milestone 3: main menu, track selection, multiplayer race flow

Status: compiled + runtime-tested (standalone) + multiplayer-tested over local IP (2 instances). A full EOS session is untested.

- Main menu: real labels (PLAY SOLO / PLAY MULTIPLAYER / GARAGE / SETTINGS / EXIT GAME). Account state shows
  OFFLINE / SIGNING IN / SIGNED IN / CONNECTION ERROR. Multiplayer starts Epic login when signed out.
  Sub-label font switched to Roboto (the demo font had no digits).
- Solo flow: Track Selection → Garage → race on the chosen track.
- Track catalog `DA_DS2Tracks` with 5 tracks (see `Docs/DS2_TRACKS.md`). Route, AI and mode flags. Real
  preview captures plus MapSelector loading art. Desert, Kashmir and Sakura added to MapsToCook; `/Game/DS2`
  is always cooked.
- Race mode builds routes from DS1 checkpoints. The grid follows the road or uses hand-placed PlayerStarts.
- All screen WBPs reparented to their DS2 classes, class defaults and nav labels set.
- Legacy DriftMaster `WBP_Gauge` removed from the race HUD.
- Fixes found while testing multiplayer:
  - A client joining without visiting the Garage sent no vehicle and was stuck on "Validating...". It now
    submits the catalog default, which the server still validates.
  - Seamless travel (lobby → race) showed a black screen for ~30 s. The DS2 loading screen is now shown on the
    game viewport for the whole travel, with the track's art.
  - Lobby track cards are updated in place instead of being recreated.
  - Lobby log lines for host track selection and ready changes.

## 2026-12-08 — Milestone 2b: MYMAP showroom + all Widget Blueprints (editor content)

Status: Created + Configured + Compiled (widgets) + Runtime-tested in PIE (showroom/cameras only).

- MYMAP showroom (folder `DS2_Showroom` in the Outliner): 32 m x 32 m graphite room at Z=5000 around the
  existing GaragePlatform (now the glossy floor), metal turntable, amber base/top/blade light strips,
  emissive ceiling light bars, satin back panel, RectLight key/fill/rim/top + amber bounce lights,
  unbound PostProcess (locked exposure, vignette, bloom). Height fog density set to 0 (was 0.0436).
- Cameras: `GarageCamera` roll fixed (was -11°), tagged `DS2_GarageCam`; new `HomeCamera` tagged
  `DS2_HomeCam`; both FOV 55. `DS2GarageShowroom` pitch fixed (was -35°), yaw 200.
- Materials: `/Game/DS2/Materials/M_DS2_Surface` (BaseColor/Roughness/Metallic/Emissive params) + 7 instances.
- Widget Blueprints in `/Game/DS2/UI` (10 screens) and `/Game/DS2/UI/Components` (8 components), all
  compiled, names match the C++ BindWidget contracts.
- NOT done yet (needs the rebuilt DS2 module loaded in the editor — close the editor, the watcher
  `Saved/DS2_RebuildAndRelaunch.ps1` builds and relaunches):
  1. Reparent each WBP from UserWidget to its UDS2* class (NavItem→UDS2NavItemWidget, MainMenu→UDS2MainMenuWidget, ...).
  2. Set nav `Label`/`SubLabel` per instance and class defaults (SessionRowClass, CarCardClass, TrackCardClass,
     GarageWidgetClass, TrackSelectWidgetClass, MatchmakingWidgetClass, SettingsWidgetClass, row classes).
  3. PIE: main menu on DS2_HomeCam, Garage blend, Play Solo -> track select -> race; rerun automation tests.

## 2026-12-07 — Milestone 2a: front-end C++ for the full flow (settings, track select, matchmaking, loading, pause authority)
Status: **written + compiled (UBT, 0 errors / 0 warnings); NOT yet loaded in the editor** (the running editor locks the DLL; needs one editor restart).
Milestone 1 code (race layer, drift scoring, vehicle lock) also compiled cleanly in the same build.

### New (`DS2FrontEndWidgets.h/.cpp`)
- `UDS2SettingsSubsystem` — Master/Music/SFX volume through the existing DS1 sound classes + mixes (`/Game/Audio/SC_Game*`, `Mix_Game*`), persisted in GameUserSettings.ini, re-applied after every map load.
- `UDS2SettingsWidget` (WBP_Settings) — volumes (live), quality / resolution / window mode / VSync via UGameUserSettings (Apply + Save), real DriftMaster control reference; window/resolution hidden on Android.
- `UDS2TrackSelectWidget` (WBP_TrackSelection) — catalog tracks whose maps exist, preview texture or "no preview" panel, prev/next, confirm.
- `UDS2MatchmakingWidget` (WBP_Matchmaking) — host (2–8), find, refresh, real EOS rows, busy/spinner state, identity + selected car, errors.
- `UDS2LoadingScreenWidget` + `UDS2LoadingScreenSubsystem` (WBP_LoadingScreen via MoviePlayer; standalone/packaged only).

### Changed
- Main menu: `Nav_Settings`, `Nav_Guest`, Play Solo → track selection, Multiplayer → matchmaking overlay; Multiplayer now unlocks only when an EOS user is logged in (not merely when EOS is initialised).
- Pause: `Nav_Settings`, `Nav_Restart` (solo/standalone only), `Nav_ReturnLobby` (online host only, checked server-side in `ADS2RaceGameMode::HostRequestReturnToLobby`).
- `StartSoloRace` now passes `?Track=` so the race uses the chosen track's name/laps.
- Config: widget classes renamed to `WBP_MainMenu / WBP_Lobby / WBP_RaceHUD / WBP_PauseMenu / WBP_RaceResults / WBP_LoadingScreen` under `/Game/DS2/UI`.

### Guest login finding
OnlineSubsystemEOS in UE 5.8 accepts only `accountportal / developer / exchangecode / externalauth / password / persistentauth` (checked in the shipped binary); it has no Device ID path, and sessions need a user known to its UserManager. Genuine guest login therefore needs either Online Services v2 (`OnlineServicesEOSGS` has `ExternalLoginType::DeviceIdAccessToken`) or an OSS fork with Device ID (EOSIntegrationKit, source in Downloads, targets 5.6). Until one is integrated, "Play as Guest" is shown but locked; it does not fake an identity.
## 2026-12-07 â€” Milestone 1: race layer, drift scoring, vehicle lock, HUD data, dev auth, config split
Status: **written, NOT yet compiled** (no build tool reachable from the assistant's session). Build it first.

### New
- `ADS2RaceCheckpoint` â€” gate actor (box, no collision). Index 0 = start/finish.
- `UDS2DriftScoreComponent` â€” server-side drift scoring from the car body's real slip angle + speed.
- `UDS2RaceWidgetBase / UDS2DriveHudWidget / UDS2PauseMenuWidget / UDS2ResultsWidget` â€” data-only parents for UMG widgets.
- `ADS2TransitionGameMode` â€” neutral GlobalDefaultGameMode (TransitionMap no longer gets the menu GameMode).
- Automation test `DS2.Race.ProgressAndFormatting`.

### Changed
- `ADS2RaceGameState` â€” phases WaitingForPlayers â†’ Countdown â†’ Racing â†’ Results (+ FreeDrive), laps, checkpoints, server-time clocks.
- `ADS2PlayerState` â€” replicated lap / next gate / position / finish / best lap / drift score, combo, multiplier, drift events.
- `ADS2RaceGameMode` â€” race lifecycle, grid freeze, checkpoint & lap tracking, positions, finish + 45 s timeout, results, ServerTravel back to lobby; drift scorer attached to every car; **authoritative vehicle-lock enforcement**; grid by `PlayerStartTag` `Grid1..Grid8`; `AreDS2RaceRulesActive` Blueprint node.
- `ADS2RacePlayerController` â€” calls lock enforcement on possess; creates HUD / pause (Esc, gamepad Start, Android Back) / results widgets from config; hides DriftMaster's WBP_Gauge only when the DS2 HUD exists.
- `ADS2LobbyGameMode` â€” passes `?Track=` to the race; players returning from a race are un-readied; Logout status refresh deferred one tick.
- `UDS2OnlineSubsystem` â€” `-DS2DevAuth=<name>` developer login; leaving never strands you if EOS rejects DestroySession.
- `FDS2TrackDefinition::DefaultLaps`.
- Config: DefaultEngine.ini now tracked without credentials; EOS artifact + AFS token moved to git-ignored `Config/Windows/WindowsEngine.ini` and `Config/Android/AndroidEngine.ini`. GlobalDefaultGameMode â†’ DS2TransitionGameMode.

