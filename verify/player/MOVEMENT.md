# Player movement phases

Type B lane `pl_movement`. Registered sub-phases from `LuminiteTickPhases.cs`:

| Phase | Oracle | Census |
|-------|--------|--------|
| `player.UpdateSitting` | `PlayerSittingHelper.UpdateSitting` `PlayerSittingHelper.cs:45` | `Player.cs:21791` |
| `player.UpdateState` | `PlayerSleepingHelper.UpdateState` `PlayerSleepingHelper.cs:66` | `Player.cs:21792` |
| `player.UpdateHorizontalSpeeds` | `ExtraJumpLoader.UpdateHorizontalSpeeds` `ExtraJumpLoader.cs:125` | `Player.cs:22196` |
| `player.UpdatePlayerPosition` | `PressurePlateHelper.UpdatePlayerPosition` `PressurePlateHelper.cs:45` | `Player.cs:23463` |

`player.UpdateEffects` and `player.UpdateDrill` are out of scope. Every other `player.*` name stays `TR_TICK_ERR_UNIMPLEMENTED`.

## Fixtures

Captured with `cs/luminite-tick.sh scenario` from b107, dedicated-server, loadout copper shortsword/pickaxe/axe. Then `step <checkpoint> <phase> 0`. Layout:

`out/cs/tick/player-movement-v1/<case>/<phase>/{before,after,sidecar.json}`

| Case | How it was built |
|------|------------------|
| idle | scenario `player.x=26600` `player.y=4560` (flat ground, Blue Slime ground neighborhood) |
| move-right | idle checkpoint, native codec set `controlRight=1`, re-encoded |
| move-left | idle checkpoint, native codec set `controlLeft=1`, re-encoded |
| jump | idle checkpoint, native codec set `velocity.Y=-5.01` and raised `position.Y` by 48 px |
| slope | scenario `player.x=888` `player.y=5792` |
| platform | scenario `player.x=54808` `player.y=3376` |
| water | scenario `player.x=4984` `player.y=4800`, native codec set `wet=1` |

Scenario cannot set `controlLeft`, `controlRight`, `controlJump`, `velocity`, or `wet`. Those keys are missing from `LuminiteTickScenario`. Idle/slope/platform/water positions use `player.x` / `player.y`. Control, jump, and wet cases are native mutations of the idle or water checkpoint.

## Bound behavior

A clean dedicated-server player is not sitting and not sleeping. `UpdateSitting` returns. `UpdateState` writes `timeSleeping=0`. `extraJumps` is unbound, so no extra jump can be `Active` in bound state; `UpdateHorizontalSpeeds` does not change `runAcceleration` / `maxRunSpeed`. `PressurePlateHelper.PlayerLastPosition` is unbound and starts at Zero after restore; `UpdatePlayerPosition` scans tiles and fails closed if it would `MoveInto` / `MoveAwayFrom` a weighted pressure plate (tile 428, wiring deferred).

Occupied sitting or sleeping fails closed with the oracle line. Wiring poke fails closed with the oracle line.

## Gate

```
make -C hellstone tick-accept-player-movement
```

runs every `tick/confs/player-movement/*.conf` through `tick-accept-fast` and the ASan/UBSan `tick_accept` binary. A focused unit test never proves parity.
