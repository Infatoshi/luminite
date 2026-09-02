# World update (WU) port

Phase `world` is `WorldGen.UpdateWorld` / `UpdateWorld_Inner` (census
`phases.json`, Main.cs:15467, WorldGen.cs:52974-53127). Dedicated-server
semantics. Integer state exact. Float state by bit pattern. Unknown tile
types and unported bodies fail closed with `TR_TICK_ERR_UNIMPLEMENTED`
naming the oracle line.

`step-v1/world` draw_count is 741. Random-tick tile types that fixture
actually visited: 0, 1, 25, 40, 41, 53, 57, 58, 59, 60, 61, 112, 123,
147, 161, 162, 166, 167, 168, 169, 189, 226, 323, 373, 396, 397, 539,
636.

## Ported

- `UpdateWorld` / `UpdateWorld_Inner` outer method (WorldGen.cs:52974-53127):
  infection flag, Wiring.UpdateMech no-op when `numMechs==0`,
  TELogicSensor.UpdateStart FillPlayerHitboxes, skipCount cadence,
  `GetWorldUpdateRate`, spawnDelay, overground/underground loops,
  daytime early return.
- `Liquid.skipCount`: 0->1 skips `UpdateLiquid`; 1->2 runs it and resets.
- `Liquid.UpdateLiquid` / `Update` / `AddWater` / `DelWater` / `LiquidCheck`
  (Liquid.cs:324-1277) including lava/water mix and below-mix.
- `UpdateWorld_OvergroundTile` / `UndergroundTile` dispatch.
- `UpdateWorld_GrassGrowth` underground type 60 (jungle): PlaceTile 61
  fail-closed, SpreadGrass 59->60, Next(25) jungle plant fail-closed.
- Overground type 2 grass: SpreadGrass onto dirt (0).
- Overground type 60 jungle: Next(7)/Next(500)/Next(25) else-if, then
  SpreadGrass 59->60.
- Moss (type 539 and `Main.tileMoss` / moss brick): MossConversion,
  SpreadGrass onto stone/brick, Next(6)+Next(4) plant; PlaceTile 184
  fail-closed when it would place.
- Type 61 bloom (both nactive blocks).
- Type 3 bloom to 73, type 110 bloom to 113.
- GrowWeb: Next(10), maybe Next(2,4); PlaceTile 51 fail-closed.
- Second underground nactive tail: jungle/ash/mushroom vine Next, place
  fail-closed.
- TELogicSensor.playerBox fill from `Main.player` getRect.

## Fail-closed (oracle line)

See `WU_UNIMP` / `WU_UNIMP_LIQ` sites in
`hellstone/src/world/{update_world,liquid,tile_growth}.c`. Named bodies
include: PlantAlch 53056, CountTiles 53010, hardUpdateWorld 51439,
GrowCactus 53274, PlaceTile lily/cattail 53255/53260, GrowTree sapling
53421, vine place 53589/54142/54587, jungle PlaceTile 61 55218,
PlaceJunglePlant 55229, GrowTree 55225, moss PlaceTile 184 54466,
GrowWeb PlaceTile 51 54706, TileEntity.ByID 53000, falling star 53090,
LiquidBuffer.AddBuffer 915, StartPanic 784, SettleWaterAt 111.

## Cases

| case | fixture | notes |
|------|---------|-------|
| step-v1/world | `/home/infatoshi/dev/luminite/out/cs/tick/step-v1/world` | tick 1, skipCount cadence, 741 draws |
| tick-1 (day) | `out/cs/tick/world-update-v1/tick-1` | scenario-clean-a, day_time, 741 draws |
| tick-2 | `out/cs/tick/world-update-v1/tick-2` | chained after tick-1; UpdateLiquid runs |
| night | `out/cs/tick/world-update-v1/night` | day_time=false time=0, then step world |
| tick-3..5 | captured under world-update-v1/tick-{3,4,5} | not in the gate; TileFrame merge frames after SpreadGrass (WorldGen.cs:61533 Next(0,3) then merge lookup, not SelfFrame8Way) |

Liquid motion is tick-2: skipCount was 1, so UpdateLiquid walks the
settled b107 queue (11212 slots), including lava/water LiquidCheck mix.
A separate native-edit hole fixture is listed under remaining gaps.

## Gate

`make -C hellstone tick-accept-world-update`
