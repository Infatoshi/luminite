# Tick scenario

`scenario` builds a tick checkpoint from oracle worldgen boundary 107. It boots dedicated-server (`Main.dedServ`), restores b107, constructs player slot 0 the way `new Player()` joins (loader arrays allocated), clears NPC, projectile, item, gore, dust, and popup pools, then applies time, weather, player position, and entity spawns from config.

Unknown spawn IDs fail closed. Restore of the resulting checkpoint does not call `SetDefaults`.

## Command

```
bash cs/luminite-tick.sh scenario [dest] [key=value ...]
```

`dest` defaults to `out/cs/tick/scenario`. Extra arguments after dest are `key=value` overrides written into the flat config. Repeatable spawn keys may appear more than once.

Spawn values are `<type>@<x>,<y>` with integer pixel coordinates. `NPC.NewNPC` / `Item.NewItem` / `Projectile.NewProjectile` treat `x,y` as bottom-center. `player.x` is the player center pixel; `player.y` is the feet pixel. Both player keys must be set together.

| Key | Meaning |
|-----|---------|
| `spawn.npc` | NPC type at pixel `x,y` (repeatable) |
| `spawn.item` | item type at pixel `x,y` (repeatable) |
| `spawn.projectile` | projectile type at pixel `x,y` (repeatable) |
| `player.x` | player center X in pixels |
| `player.y` | player feet Y in pixels |
| `time` | `Main.time` |
| `day_time` | `Main.dayTime` |
| `moon_phase` | `Main.moonPhase` |
| `raining` | `Main.raining` |
| `wind` | `Main.windSpeedCurrent` |
| `scan_report` | absolute JSON path; scan b107 for the nine Blue Slime neighborhoods |

`cs/tick-scenario-check.sh <checkpoint>` reads `sections/collections.bin` and requires zero active `Main.projectile`, `Main.item`, `Main.gore`, and `Main.dust`.

## Scan rules

Scan walks tiles after the b107 restore. Surface band first (`worldSurface-60` .. `worldSurface+100`), then the full interior if a case is missing. Origin `(tile_x, tile_y)` is the air cell the slime stands in. Floor is `y+1` unless noted. Coordinates below are from seed 12345 small world, `worldSurface = 307`.

| Case | Rule |
|------|------|
| ground | 9-tile flat solid floor (`x-4..x+4`), 3 air tiles above, no liquid, no slope, no half-brick |
| jump | solid floor at `(x-1,y+1)` and `(x,y+1)`; one-tile step up at `(x+1,y)` and `(x+2,y)`; air above both |
| fall | solid under `(x-1,x)`; at least 8 air tiles of drop immediately to the right; solid landing 12 tiles down |
| wall | solid floor at `x-2..x`; 5-tile-tall solid wall at `x+1` |
| slope | sloped solid at `(x,y+1)` under air, no liquid |
| platform | 7 platform tiles at `y+1` with air above and air below |
| water | water pool at least 5x2 (`liquid >= 128`, liquid type water) over a solid floor |
| target-left | same ground neighborhood; player 4 tiles left of the slime |
| target-right | same ground neighborhood; player 4 tiles right of the slime |

Actor placement: slime bottom-center at `(tile_x*16+8, (tile_y+1)*16)` except water, which stands on the pool floor (`(tile_y+2)*16`). Jump puts the player on the step. Fall and wall put the player 3 tiles to the right of the slime so AI walks into the drop or the wall.

## Blue Slime fixture set

NPC type 1, aiStyle 1. Each case under `out/cs/tick/npc-style1-v1/<case>/` has `scenario/`, `step/` (`npc[0]` type B), and `tape-120/` (120 idle ticks, `digest_every = 1`). Two independent runs agreed on `records_sha256` and on every byte of `tape-120/final/` except `identity.json` and `manifest.json`. Two clean `scenario` runs agreed the same way (root `df2b23d5ef84f781ca2c4928a0479d62fbff11b49c94a47e276e5d1f810f997c`). Schema sha `c95613712fdc0c2e94b178ce67f5c46c8175274072629062d052483a68a243e0`.

| Case | tile | npc px | player px | records_sha256 |
|------|------|--------|-----------|----------------|
| ground | 1656,284 | 26504,4560 | 26600,4560 | `71212b289e8cfcaf1383d3bd3d4a50cf08d76870b0f0cbd3c9edfb1a10f46ebc` |
| jump | 1852,389 | 29640,6240 | 29656,6224 | `08a3730afc34b468abd0c29e84bb5a7705a5071a6ab3d566fa47d19195c2577a` |
| fall | 90,359 | 1448,5760 | 1496,5760 | `7dc8e8d099b03bab761a8912cd8c81da68dcf9fe803b8dd474203e1b64a1d580` |
| wall | 137,306 | 2200,4912 | 2248,4912 | `00c68724abaa14c71f068b8573e3648b37fc25ac972a7b4fdc885b8b93ba0a75` |
| slope | 80,361 | 1288,5792 | 888,5792 | `0504c142a5a68d5c930c799c6a32ddce7deefd8e2fb7da606b04f091387ce292` |
| platform | 3434,210 | 54952,3376 | 54808,3376 | `a82cffc37197c9441a528c873711e97f5b4af5091d46353f02530e06e290dc7e` |
| water | 298,298 | 4776,4800 | 4984,4800 | `a7d582a70796a05416d8171031eef1790c3b3e28ce97533d2e6042fc498cb169` |
| target-left | 1656,284 | 26504,4560 | 26440,4560 | `3281246181883ee708b3454292cde9cec3467a80df8474451f12ef0d0ec02cdb` |
| target-right | 1656,284 | 26504,4560 | 26568,4560 | `0bb2876ea0330c33c505a25a40344095bfd14c2aad383e5a48dbf235990d4f75` |

`step player` on the clean scenario exits 0. After restore, `Player.Update` still hits a null `damageData` (`tmodloader_hook`, skipped by schema-v3) inside `ResetEffects`; `Main.ignoreErrors` swallows it. NPC `step`/`tape` fixtures are still deterministic. Schema must persist those loader arrays, or step/tape must reallocate them after restore, before a full player tick is a parity unit.
