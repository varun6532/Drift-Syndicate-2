# DS2 maps (`/Game/DS2_Work`)

Every map Drift Syndicate 2 loads lives under `/Game/DS2_Work/Maps`. The DS1 and DriftMaster originals are untouched, so DS1 keeps working, and DS2 never edits them.

| Role | DS2 map | Came from | How |
|---|---|---|---|
| Main menu + garage (boot map) | `Frontend/DS2_MainMenu` | `/Game/MYMAP` | Copied with all 173 World Partition actors; original removed |
| Multiplayer lobby | `Frontend/DS2_Lobby` | `/Game/Maps/LobbyMap` | Copied; original removed |
| Seamless-travel hop | `Frontend/DS2_Transition` | `/Game/Maps/TransitionMap` | Copied; original removed |
| Free drive | `Tracks/DS2_FreeDrive_CompactArena` | `/Game/Maps/CompactDriftCircuit` | Copied; original removed |
| Track: Drift Master Circuit | `Tracks/DS2_Track_DriftMasterCircuit` | `/Game/DriftMaster/Maps/MainMap` | Copied; **original kept** (DriftMaster) |
| Track: Desert Town | `Tracks/DS2_Track_DesertTown` | `/Game/Maps/Maps_All/Desert` | Copied; **original kept** (DS1) |
| Track: Kashmir Valley | `Tracks/DS2_Track_KashmirValley` | `/Game/Maps/Maps_All/Kashmir` | Copied; **original kept** (DS1) |
| Track: Sakura Coast | `Tracks/DS2_Track_SakuraCoast` | `/Game/Maps/Maps_All/Sakura` | Copied; **original kept** (DS1) |

Every copy was checked against its source: the actor counts match (MainMenu 173 / 173, Desert 180, Kashmir 403, Sakura 313, DriftMaster Circuit 32).

## Where the paths are set
- `Config/DefaultEngine.ini`: `GameDefaultMap`, `ServerDefaultMap` and `TransitionMap`.
- `Config/DefaultGame.ini` `[DS2Online]`: `MainMenuMapPath`, `LobbyMapPath`, `TransitionMapPath` and `SoloMapPath`. It also has the `+MapsToCook` list.
- `/Game/DS2/Data/DA_DS2Tracks`: `MapAsset`, the card `PreviewTexture` and the `LoadingImage` for each track. There is a code fallback in `UDS2CatalogSubsystem::PopulateDefaultTracks`.
- The loading screen recognises `DS2_Transition`, `DS2_Lobby` and `DS2_MainMenu` by their short names (`DS2FrontEndWidgets.cpp`).

## Lobby blueprints (`/Game/DS2_Work/Blueprints/Lobby`)
- `BP_LobbyCar` is the car the lobby spawns on each pad, via `[DS2Lobby] LobbyCarClass`. It registers itself with the director when it spawns and unregisters when it is removed.
- `BP_LobbyCameraDirector` cycles only between the registered (connected) cars and never frames empty bays. It uses two shared `BP_CarShowcaseRig`s, so every cut is a 1.5 s blend.
- `BP_LobbyHandheldShake` adds a subtle camera sway. (The old `BP_CarSpawn` bay markers were removed from the map; bay transforms live on `DS2LobbyShowroomManager.PadRelativeTransforms`.)

## Lobby set ("private underground motorsport club")
`DS2_Lobby` is built by `Tools/DS2Lobby/build_lobby.py`, which is idempotent: it clears its own `Lobby/Arch`, `Lobby/Light` and `Lobby/Display` outliner folders and rebuilds them. To change the set, edit the script and re-run it as a commandlet (the header has the command). Make sure the editor is not on DS2_Lobby when you do.
- **8 display bays**: two angled rows of 4 (cars at 20° to the centre aisle, 750 cm apart). The low camera sweeps of `BP_CarShowcaseRig` (about 600 cm radius) therefore never pass through a neighbouring car. Each bay has a gloss plinth with an amber lip and an overhead softbox with its own rect key light.
- **Empty bays**: `DS2LobbyShowroomManager.PadKeyLights` drop to 22% while a bay is open, and `EmptyPadMarkers` (a "BAY 0N · OPEN" plate on the plinth) show only while no car is parked there. Both are driven by the replicated PlayerState.
- **Signage** (`ADS2LobbySign`, world-space UMG built in code): "DRIFT SYNDICATE 2" on all four walls. The Indian flag (`T_DS2_Flag_India`, drawn to the 3:2 spec with a 24-spoke Ashoka Chakra) is centred on the middle (identity) wall.
- **Track board** (`ADS2LobbyTrackBoard`, back-left corner): reads `ADS2LobbyGameState::SelectedTrackId` plus the catalog. It shows the real track name, preview, route facts and the host who picked it. It is display only; the host still changes the track in the lobby UI.
- **Lighting**: every light is Movable (no light build needed). The post-process volume uses a fixed exposure of EV100 3, so the emissive and UMG signage reads consistently. Materials are in `/Game/DS2_Work/Materials` (`MI_DS2_*`).
- **Dev-only QA cvars** (compiled out of Shipping): `ds2.Lobby.DebugFillPads N` shows the default car on N open pads; `ds2.Lobby.DebugCam X_Y_Z_Pitch_Yaw_FOV` holds the view.

## Not in git
The four track copies (≈120 MB) are left untracked. That matches `Content/Maps/Maps_All`, which they depend on and which is not tracked either.
