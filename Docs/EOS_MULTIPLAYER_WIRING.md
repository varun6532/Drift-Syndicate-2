# DS2 EOS multiplayer wiring

DS2 uses one online stack: `OnlineSubsystemEOS` plus `SocketSubsystemEOS`'s
`NetDriverEOS`.  The legacy `WBP_Multiplayer` still contains its original LAN
`Open Level` nodes, so wire its buttons to the game-instance subsystem before
shipping the menu:

1. From `Get Game Instance`, use `Get Game Instance Subsystem` with class
   `DS2OnlineSubsystem`.
2. Login button: call `Login To EOS`; show the `On EOS Login Complete` result.
3. Host button: call `Host Session` with
   `/Game/DriftMaster/Maps/MainMap` and the desired player count. Do not use
   `Open Level ... listen`; the subsystem creates the EOS session and performs
   listen-server travel after EOS acknowledges it.
4. Join button: call `Find Sessions`, render `On Session Search Complete`
   results, then pass the selected `SearchResultIndex` to `Join Session By
   Index`. Do not accept or travel to a raw IP address for EOS matchmaking.
5. Leave/return controls: call `Leave Session` or `Return To Main Menu` and
   bind the operation delegates to the existing connection-message UI.

`BP_MainDriftController` is deliberately unchanged. Its documented authority
checks, server input RPCs, replicated driver/powertrain/tire presentation, and
server vehicle replacement/possession continue to own DriftMaster gameplay.

## Test matrix

- Launch two packaged Development builds using different Epic accounts.
- Login both, host from the first build, find and join from the second.
- Confirm `NetDriverEOS` and an EOS P2P connection in both logs.
- Verify each player owns only its own vehicle, vehicle changes remain server
  authoritative, and host/client leave returns to the menu cleanly.
- Repeat Windows host -> Android client and Android host -> Windows client.
