# DS2 Tracks

The track list comes from `DA_DS2Tracks` (`/Game/DS2/Data/DA_DS2Tracks`, set by `[DS2Catalog] TrackCatalogAsset`
in `DefaultGame.ini`). `UDS2CatalogSubsystem::PopulateDefaultTracks` holds the same five tracks as a fallback
for when the asset is missing or empty. `DA_TrackCatalog` (two tracks) is no longer referenced. It could not
be rewritten while the open editor held it, and can be deleted after an editor restart.

| Id | Map | Mode | Route | AI | Laps | Loading art |
|---|---|---|---|---|---|---|
| `main_circuit` | `/Game/DriftMaster/Maps/MainMap` | Circuit race | 23 DS2 gates generated from `BP_AI_TrackSpline` (1.6 km loop) | 3 DriftMaster AI in solo | 3 | in-game capture |
| `desert` | `/Game/Maps/Maps_All/Desert` | Circuit race | 5 DS1 `BP_Checkpoint` gates | none (no AI spline) | 3 | MapSelector `ScreenShot00004` |
| `kashmir` | `/Game/Maps/Maps_All/Kashmir` | Circuit race | 6 DS1 `BP_Checkpoint` gates | none | 2 | MapSelector `ScreenShot00001` |
| `sakura` | `/Game/Maps/Maps_All/Sakura` | Circuit race | 5 DS1 `BP_Checkpoint` gates | none | 3 | MapSelector `ScreenShot00003` |
| `compact_circuit` | `/Game/Maps/CompactDriftCircuit` | Free drive | none | none | – | in-game capture |

Excluded: `Garden_of_Despair1`. It contains only a `WorldDataLayers` actor, with no geometry and no start,
and MapSelector has no `ScreenShot00005` for it. HLOD, `_GENERATED` and `UDS_LevelData` assets are not maps
and are not listed.

## How a race route is built (`ADS2RaceGameMode::EnsureRoute`)
1. Hand-placed `ADS2RaceCheckpoint` gates in the map are used as they are.
2. Otherwise DS1 `BP_Checkpoint` actors (int `CheckpointIndex`) become DS2 gates. The last DS1 gate sits
   beside the start and becomes the start/finish line. The DS1 actors are not modified.
3. Otherwise a `BP_AI_TrackSpline` is sampled into gates, and DriftMaster AI can race.
4. Otherwise the map is free drive.

## Grid
- **Two or more PlayerStarts in the map:** they are the grid, pole = nearest the start/finish gate.
  Placing 8 PlayerStarts on a DS1 map overrides everything below.
- **One PlayerStart (all DS1 maps today):** 8 slots are generated. The road (landscape-spline mesh) is traced
  backwards from the start in 3 m steps, and slots are placed in two columns inside the road edges, facing
  the road, each checked for flat ground and a car-sized clear box. Measured: 8/8 slots on the road on
  Desert, Kashmir and Sakura.

## Previews
`/Game/DS2/Tracks/Previews/T_TrackPreview_<id>` are 640x360 crops of real standalone-game captures taken at
each map's PlayerStart (Track Selection and lobby cards). The loading screen uses `LoadingImage` when it is
set, otherwise the preview.

## Verification status (2026-12-08)
- Runtime-tested (standalone): every map loads and the route builds. Solo flow Menu → Track → Garage → Race
  on Desert. Kashmir, Sakura and Compact were launched directly.
- Multiplayer-tested over local IP (two instances on one PC, EOS disabled on the command line for the test):
  lobby join, host-only track pick, client sees it, both ready, host starts, both travel to Desert, Kashmir and
  Sakura and race (2 players, replicated standings). One DS1 lap was counted in a live MP race (driven by hand).
- Not tested: a full EOS session between two Epic accounts; a full unattended lap on DS1 maps (the test
  autopilot needs an AI spline).
