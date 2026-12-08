# DS2 Economy and Persistent Player Save (Phase 1)

Status, 2026-12-08:
- C++ compiled.
- 23/23 DS2 automation tests pass.
- Restart persistence verified across 7 separate game launches, killed without a clean exit.
- Garage, main menu and results screens checked in a standalone game.
- Guest (Device ID) online login is **not working yet** (see "Guest login").

## What the player sees

- **Credits (CR)** is the only currency. It is earned only from finished single-player races. There is no real money.
- A brand-new profile starts with **3,000 CR** and **one free car, the Apex TYAE8**. Both are granted once, when the profile is created, never on later launches.
- Every other car is **locked** until it is bought in the Garage.
  - Owned cars show OWNED / SELECTED and can be selected.
  - Locked cars show their price, a LOCKED tag and a BUY CAR button.
  - Buying takes two presses: BUY CAR, then CONFIRM PURCHASE.
  - If the player is short of Credits, the screen says how much more they need.
- The Main Menu and Garage show the balance (read from the saved profile) and the driver name.
- On the very first launch the game asks for a **driver name** (3–16 characters: letters, digits, space, `_ - .`).
  - The name is saved and never asked for again.
  - It is used as the online nickname.

## Cars, prices and handling

The garage order is the progression order: starter first, then by price. All cars use the DriftMaster **drift setup** (grip mode off, soft spring damping 1120). Higher tiers add power and steering, and only a little rear traction, so they stay slideable. Top speed is capped at 270 km/h; the earlier GT setups (300 km/h, 8 gears, grip mode) made drifting very hard.

| Car | Price | Top speed | Accel | Steering | Traction | Gears | Extras |
|---|---|---|---|---|---|---|---|
| Apex TYAE8 | free (starter) | 240 | 1140 | 155 | 0.0052 | 5 | – |
| VS EB Collector | 6,000 | 245 | 1220 | 155 | 0.0065 | 5 | turbo |
| VM Opamp | 12,000 | 250 | 1300 | 160 | 0.0070 | 5 | anti-lag |
| VS Toxec | 20,000 | 255 | 1380 | 165 | 0.0080 | 6 | anti-lag |
| VM Kerosene | 32,000 | 260 | 1460 | 175 | 0.0090 | 6 | turbo |
| Apex 7MKS | 50,000 | 270 | 1540 | 170 | 0.0100 | 6 | turbo + anti-lag |

Where the data lives (nothing is hard-coded in UI or gameplay):

- **Prices, flags and display stats:** `/Game/DS2/Data/DA_VehicleCatalog`. The fields are `PurchasePrice`, `bPurchasable` and `bStarterVehicle`. The code defaults in `DS2CatalogSubsystem.cpp` are only a fallback.
- **Real handling:** the matching `cars List` entry inside each car Blueprint in `/Game/DS2_Work/Cars`. DriftMaster reads the entry whose `name` equals the Blueprint name.
- The DriftMaster demo cars (drift, gt, offroad, tuner) stay in the catalog but are not ownable. They are hidden from the garage and refused online.

## Rewards

Rewards come from `UDS2PlayerProfileSubsystem::AwardRaceCredits(FDS2RaceRewardRequest)`. This is the event API Phase 2's timed races will call. The amounts are in **Project Settings → Game → DS2 Economy** (`UDS2EconomySettings`, `Config/DefaultGame.ini`).

| Difficulty | 1st | 2nd | 3rd | other finish | solo clock run | first clear bonus |
|---|---|---|---|---|---|---|
| Easy | 1,800 | 1,300 | 1,000 | 700 | 900 | 600 |
| Normal | 2,500 | 1,800 | 1,400 | 1,000 | 1,200 | 1,000 |
| Hard | 3,500 | 2,600 | 2,000 | 1,400 | 1,700 | 1,500 |
| Expert | 5,000 | 3,600 | 2,800 | 2,000 | 2,400 | 2,000 |

- Per-event multipliers are set in `EventOverrides`.
- Today the circuit races report as event `circuit_<trackId>`. The difficulty comes from `?Difficulty=` (default Normal).

A race pays only when all of these hold:
- the race is offline (`NM_Standalone`);
- the track has a real route;
- the local player actually finished.

Opening a map, a DNF, free drive and online races pay 0.

Every race start gets a new `RaceInstanceId`. The profile stores the last 64 ids, so a repeated callback, a rebuilt results screen or a restart cannot pay the same race twice.

## Save system

- `UDS2PlayerSaveGame` (versioned: `SaveVersion`, `MigrateProfile`) is owned by `UDS2PlayerProfileSubsystem` (a GameInstance subsystem).
- **Contents:**
  - Credits, lifetime earned and spent
  - owned cars, selected car, starter-granted flag
  - driver name
  - completed events, per-event records (best time, best lap, best position, wins)
  - purchase history
  - rewarded race ids
- **When it saves:** immediately after every purchase, selection, reward and name change. If a save fails, the change is rolled back. Closing the game is not relied on.
- **Where:**
  - **Files:** slot `DS2_PlayerProfile` plus a `DS2_PlayerProfile_backup` copy.
  - **Path:** the platform save folder, the same one SaveGameToSlot uses. On Windows that is `Saved/SaveGames`; on Android it is the app's internal storage.
- **Integrity:** each file ends with a footer holding a magic tag, the payload size and a CRC32. Bytes that fail the check are **never** handed to the engine's deserializer, which otherwise crashes on corrupt data; the automation run reproduced that crash.
- **Recovery:**
  - The backup is written first, then the main file, so a crash mid-write leaves the other copy intact and loading falls back to it.
  - If both copies are unreadable, the damaged file is copied to `<slot>_unreadable_<time>` before a new profile is created. Progress is never silently overwritten.

## Multiplayer and what is NOT secure

- The Garage and the multiplayer car list offer only cars the player owns.
- **The host rejects demo, unknown and non-ownable car ids** (lobby join URL and profile submit).
  - The host checks real ownership only for its own car.
- **Honest limitation:** the profile is a local file. A determined player can edit their save to give themselves Credits or cars, and a remote host cannot see another player's save. The CRC detects corruption; it does not stop deliberate edits.
  - Making ownership cheat-proof needs a server-side inventory, for example EOS Player Data Storage with server validation or a backend.
  - This matters only for online fairness: every car is on the same performance ladder, and there is nothing paid to unlock.

## Guest login (Device ID): status

Players without an Epic account should get an anonymous EOS identity through EOS Connect Device ID.

| Step | Result |
|---|---|
| Create / reuse the Device ID credential | **works** |
| `EOS_Connect_Login` (Device ID + display name) and CreateUser | **works**: returns a real EOS Product User |
| Hand-off to UE's OnlineSubsystemEOS (needed for lobbies and P2P) | **fails** |

The failure, from the log: `ConnectLoginNoEAS ... EOS_InvalidParameters`, "UserLoginInfo must not be null".

The engine plugin's Connect-only login path does not pass the display name that EOS requires for Device ID. The plugin is binary-only in the launcher engine, so the project cannot patch it. The game handles this safely: it shows CONNECTION ERROR and stays fully usable. Options:

1. Build the OnlineSubsystemEOS plugin from engine source with a one-line fix (pass `UserLoginInfo.DisplayName`).
2. Move multiplayer to the newer OnlineServicesEOS (OSS v2) Auth.
3. Offer guests LAN / direct-IP play instead.

## Developer tools (not in Shipping builds)

- **Console commands:**
  - `DS2.Profile.Dump` prints the profile.
  - `DS2.Profile.Buy <id>` buys a car.
  - `DS2.Profile.Select <id>` selects a car.
  - There is deliberately no "add Credits" command.
- **Command-line flags:**
  - `-DS2ProfileSlot=<name>` uses a separate save slot.
  - `-DS2AutopilotRewards` lets an autopilot test race (`-DS2AutopilotHumans`) earn Credits. Normally an AI-driven car earns nothing.
- Automation tests always use their own slots and never touch the player's profile.

## Tests

- `DS2.Economy.*` (16 tests): new profile, starter granted once, load existing, Credits persistence, ownership persistence, purchase, insufficient Credits, duplicate purchase, invalid car, selected-car persistence, reward paid exactly once, reward table, name persistence, unreadable-save backup, damaged-save restore from backup, catalog prices and drift tuning.
- `DS2.Online.VehiclePersistenceAndLocking` and `DS2.Lobby.AuthorityAndSecurity` were updated for ownership.
- **Restart test** (standalone `-game`, slot `DS2_RestartTest`, every process killed):

| Launch | Action | Result |
|---|---|---|
| 1 | new profile, race, 2nd of 2 | 3,000 + 2,800 → 5,800 CR |
| 2 | loads 5,800, race again | +1,800 (no repeat first-clear bonus) → 7,600 |
| 3 | buy + select EB Collector | 1,600 CR, 2 cars |
| 4 | loads 1,600 CR, 2 cars, EB Collector selected | buying it again: AlreadyOwned |
| 5 | first-launch name prompt, typed "Night Runner 22" | saved |
| 6–7 | relaunch | no name prompt, name and balance loaded; garage buy blocked with the shortfall message |
