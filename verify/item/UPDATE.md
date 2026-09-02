# Item.UpdateItem (type B)

Phase `item[slot]` runs `Item.UpdateItem` on one world item slot. Census:
`out/cs/tick/census-v1/phases.json` name `item`, Main.cs 15402-15417.

Oracle body: Item.cs 49300-49473. Callees this unit ports:

- `MoveInWorld` Item.cs 49616-49868 (gravity, wet/lava, `Collision.TileCollision`,
  `Collision.SlopeCollision` through `src/collision/`)
- `TryCombiningIntoNearbyItems` / `CombineWithNearbyItems` Item.cs 49524-50035
- `CheckLavaDeath` Item.cs 49552-49614 (type 267 fails closed)
- `DespawnIfMeetingConditions` Item.cs 49475-49522 (types 75, 4143, 3822 fail closed)
- `noGrabDelay`, `keepTime`, `ownTime`, `timeSinceItemSpawned`

Pickup (`Player.GrabItems` Player.cs 28725, `PickupItem` 28833, `GetItem` 28873,
`ItemSpace` 32298) is not called from `UpdateItem`. Helpers live in
`item_pickup.c` and fail closed if invoked. Grab-range fixtures prove the
item phase does not pull items.

`Collision.StepConveyorBelt` (Collision.cs 2823) fails closed when a conveyor
tile is in the inflated hitbox. Wet enter/leave splash dust consumes
`Main.rand` (Item.cs 49698 / 49769) and fails closed; fixtures spawn already
wet when testing water or lava.

Unknown item types fail closed. Visual branches that draw `Main.rand`
(Item.cs 50049) fail closed.

## Gate

```
make -C hellstone tick-accept-item-update
```

Conf files under `hellstone/tick/confs/item-update/` name `fixture`, `phase`,
`slot`. Each fixture is an oracle `step item[0]` capture.

## Fixtures

Under the snapshot `out/cs/tick/item-update-v1/<case>/` (and the inherited
empty-slot capture `out/cs/tick/step-v1/item[0]`):

| Case | Type | Setup |
|------|------|-------|
| empty-slot | none | inherited no-op on inactive slot 0 |
| air-fall | Dirt 2 | fall shaft, item in air |
| ground | Gel 23 | ground neighborhood |
| water | Dirt 2 | water pool, already wet |
| lava | Dirt 2 | hell layer 33608,17928 (tile 2100,1120), non-fireproof |
| merge | Dirt 2 x2 | two stacks within 30 px, step `item[0]` |
| grab-in | Wooden Sword 24 | inside default grab range 42 |
| grab-out | Wooden Sword 24 | outside grab range |
| coin-ground | Copper Coin 71 | ground neighborhood |

Types: Dirt Block 2, Gel 23, Copper Coin 71, Wooden Sword 24 (maxStack 1).
