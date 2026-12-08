# Drift Syndicate 2

**A multiplayer drift racing game built in Unreal Engine 5.8 (C++ and Blueprints).**

Online lobbies over Epic Online Services, server-authoritative races and rewards, and a drift score that reads the real physics of the car.

<p align="center">
  <img src="media/drift.gif" alt="Drifting through a checkpoint on Gunma Pass" width="600">
</p>

| | |
|---|---|
| ![Main menu](media/main_menu.jpg) | ![Garage](media/garage.jpg) |
| ![Drift on Gunma Pass](media/drift_gunma_1.jpg) | ![Drift combo on Gunma Pass](media/drift_gunma_2.jpg) |
| ![Track select](media/track_select.jpg) | ![Haruna Pass](media/haruna.jpg) |

---

## Features

### Online multiplayer
- **Epic Online Services (EOS)** sessions: host a lobby for 2 to 8 players, browse and join, or play as a guest (device sign-in)
- **Listen-server model.** The host is the authority, and `ServerTravel` moves the whole lobby to the track together.
- **Server-authoritative results and currency.** Checkpoints, laps, finish order, rewards and credits are decided only on the server, then replicated.
- **Replicated lobby and race state**: track choice, player roster, ready-up, car choice and locking, countdown, checkpoint progress, positions and finish times

### Drift scoring from real physics
`UDS2DriftScoreComponent` runs on the server and only *reads* the car's physics body, so the vehicle's handling and networking stay untouched.
- **Slip angle:** the angle between where the car points and where it is actually travelling, combined with speed
- **Scoring:** points build while a drift is held and bank when it ends; chaining drifts raises the combo multiplier
- **Combo loss:** a crash (sudden speed loss) or a spin drops the pending points

### Game modes and tracks
- **Circuit races** and **timed checkpoint events** (time attack with time bonuses per gate), solo or online
- **Touge stages** (Gunma Pass, Haruna Pass): point-to-point mountain runs. `ADS2TougeStage` reads the road's spline at runtime, trims and directs it, and writes the route into the AI driver's spline, so one map serves both a race and a free run.
- **Data-driven catalogs** for tracks and cars (data assets plus C++ subsystems)

### Garage, economy and UI
- **Showroom:** owned cars on a turntable, buy cars with credits, persistent player profile (SaveGame)
- **Glass-style UI system** written in C++ (`DS2GlassStyle`): background blur, smoked-glass panels and rounded glass buttons, applied automatically to every menu screen
- **Cinematic main-menu intro** and camera blends between menu shots
- **Speed effects** that scale with velocity

### Testing
- Unreal automation tests for multiplayer flow, the economy and timed events (`DS2MultiplayerTests.cpp`, `DS2EconomyTests.cpp`, `DS2TimedEventTests.cpp`)

---

## Code tour

About 19k lines of C++ in `Source/DS2`:

| Area | Files |
|---|---|
| Online sessions (EOS) | `DS2OnlineSubsystem` |
| Lobby | `DS2LobbyGameMode`, `DS2LobbyGameState`, `DS2LobbyPlayerController`, `DS2LobbyWidget`, `DS2LobbyShowroomManager` |
| Racing | `DS2RaceGameMode`, `DS2RaceGameState`, `DS2RacePlayerController`, `DS2RaceCheckpoint`, `DS2TougeStage` |
| Scoring and player data | `DS2DriftScoreComponent`, `DS2PlayerState`, `DS2PlayerProfileSubsystem`, `DS2PlayerSaveGame` |
| Content catalogs and economy | `DS2CatalogSubsystem`, `DS2TrackCatalog`, `DS2VehicleCatalog`, `DS2EconomyTypes`, `DS2TimedEventTypes` |
| Front end | `DS2MenuPlayerController`, `DS2ScreenWidgets`, `DS2FrontEndWidgets`, `DS2RaceWidgets`, `DS2GlassStyle`, `DS2GarageShowroom` |

Design notes are in [`Docs/`](Docs), including [multiplayer architecture](Docs/DS2_MULTIPLAYER_ARCHITECTURE.md), [EOS wiring](Docs/EOS_MULTIPLAYER_WIRING.md), [economy](Docs/DS2_ECONOMY.md) and the [test plan](Docs/DS2_TEST_PLAN.md).

---

## About this repository

This repo is a **showcase of the game's code and design**. It contains the C++ source, config and documentation.

The `Content` folder (maps, cars, environments, characters, audio) is **not included**. Many of those assets are third-party marketplace packs that can't be redistributed, and the maps are very large. That means this repo builds the C++ module but won't open as a playable project on its own.

EOS credentials are kept in git-ignored local config files and are not part of this repo.

**Built with:** Unreal Engine 5.8 · C++ · Blueprints · UMG · Epic Online Services · Enhanced Input

**Third-party content used in the full project** (not included here): the DriftMaster vehicle framework, Japanese Drift Roads (Gunma and Haruna environments) and other Fab marketplace assets, each used under its own license.

---

© varun6532. All rights reserved. The code is shared for viewing and portfolio purposes.
