# Type D fuzz corpus format

Little-endian. Version 1. One file per group. The input file and the output
file share one header. Records are fixed size. Floats are IEEE-754 raw bits.

## Header (128 bytes)

| Offset | Type | Field |
|-------:|------|-------|
| 0 | u32 | magic `0x5A464D4C` (`LMFZ`) |
| 4 | u32 | version `1` |
| 8 | u8[32] | group name, UTF-8, NUL padded |
| 40 | u32 | record_count |
| 44 | u32 | input_record_bytes |
| 48 | u32 | output_record_bytes |
| 52 | u32 | flags; bit 0 set on output files |
| 56 | u64 | corpus_seed |
| 64 | u8[64] | reserved, zero |

Input length is `128 + record_count * input_record_bytes`.
Output length is `128 + record_count * output_record_bytes`.
Unknown group names fail closed.

Groups: `numeric`, `collision_tile`, `collision_query`, `tile_query`,
`npc_helper`, `player_helper`.

Tile-based groups restore checkpoint
`/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b107`
with `Main.dedServ = true`. `numeric` does not restore a world.

The native generator (`hellstone/tests/fuzz_gen.c`) writes the input file from
`group`, `count`, `seed`, and `output`. Both echo binaries read those bytes.

## numeric

World-free. Input 64 bytes. Output 96 bytes.

### Input

| Offset | Type | Field |
|-------:|------|-------|
| 0 | f32 | a |
| 4 | f32 | b |
| 8 | f32 | c |
| 12 | f32 | d |
| 16 | f32 | e |
| 20 | f32 | f |
| 24 | f64 | x |
| 32 | f64 | y |
| 40 | i32 | n |
| 44 | u32 | record index |
| 48 | u8[16] | reserved |

### Output

| Offset | Type | Function | Field |
|-------:|------|----------|-------|
| 0 | i32 | f32_to_i32 | `(int)a` |
| 4 | i32 | f64_to_i32 | `(int)x` |
| 8 | i16 | i32_to_i16 | `(short)n` |
| 10 | i16 | f32_to_i16 | `(short)a` |
| 12 | i16 | f64_to_i16 | `(short)x` |
| 14 | i16 | pad | zero |
| 16 | f64 | math_round | `Math.Round(x)` ToEven |
| 24 | f64 | math_floor | `Math.Floor(x)` |
| 32 | f32 | mathhelper_lerp | `MathHelper.Lerp(a,b,c)` |
| 36 | f32 | mathhelper_clamp | `MathHelper.Clamp(a,b,c)` |
| 40 | f32 | vector2_distance | `Vector2.Distance((a,b),(c,d))` |
| 44 | f32 | vector2_normalize | x of `Vector2.Normalize((a,b))` |
| 48 | f32 | vector2_normalize | y |
| 52 | f32 | utils_to_rotation | `Utils.ToRotation((a,b))` |
| 56 | f32 | utils_rotated_by | x of `((a,b)).RotatedBy(y, (c,d))` |
| 60 | f32 | utils_rotated_by | y |
| 64 | f32 | utils_angle_lerp | `a.AngleLerp(b,c)` |
| 68 | f32 | utils_round | x of `Utils.Round((a,b))` |
| 72 | f32 | utils_round | y |
| 76 | f32 | utils_floor | x of `((a,b)).Floor()` (`(int)` cast) |
| 80 | f32 | utils_floor | y |
| 84 | u8[12] | pad | zero |

Native `numeric` uses `tr_f32_to_i32`, `tr_f64_to_i32`, `tr_i32_to_i16`.

## collision_tile

Needs world restore. Input 64 bytes. Output 64 bytes.

### Input

| Offset | Type | Field |
|-------:|------|-------|
| 0 | f32 | pos.x |
| 4 | f32 | pos.y |
| 8 | f32 | vel.x |
| 12 | f32 | vel.y |
| 16 | i16 | width |
| 18 | i16 | height |
| 20 | i16 | grav_dir |
| 24 | f32 | gravity |
| 28 | u8 | fall_through |
| 29 | u8 | fall2 |
| 30 | u8 | slope fall |
| 31 | u8 | even_actuated |
| 32 | u8 | check_cardinals |
| 33 | u8 | check_slopes |
| 36 | f32 | old_pos.x |
| 40 | f32 | old_pos.y |
| 44 | i32 | obj_type |
| 48 | f32 | test_magnitude |
| 52 | u8[12] | reserved |

### Output

| Offset | Type | Function | Field |
|-------:|------|----------|-------|
| 0 | f32 | tile_collision | x |
| 4 | f32 | tile_collision | y |
| 8 | u8 | tile_collision | Collision.up |
| 9 | u8 | tile_collision | Collision.down |
| 10 | u8 | solid_collision | value |
| 11 | u8 | wet_collision | value |
| 12 | f32 | slope_collision | x |
| 16 | f32 | slope_collision | y |
| 20 | f32 | slope_collision | z |
| 24 | f32 | slope_collision | w |
| 28 | u8 | stair_collision | Collision.stair |
| 29 | u8 | stair_collision | Collision.stairFall |
| 30 | u8 | slope_collision | Collision.sloping |
| 31 | u8 | lava_collision | value |
| 32 | u8 | wet_collision | Collision.honey |
| 33 | u8 | wet_collision | Collision.shimmer |
| 34 | u8 | switch_tiles | return |
| 35 | u8 | switch_tiles | side_effect (tile AABB changed) |
| 36 | f32 | any_collision | x |
| 40 | f32 | any_collision | y |
| 44 | u8 | is_clear_spot | value |
| 45 | u8[19] | pad | zero |

`StairCollision` is not a C# method. The stair fields are `Collision.stair`
and `Collision.stairFall` after `SlopeCollision`. `SwitchTiles` snapshots the
scanned tiles, reports mutation, then restores those tiles. Restore does not
call `SetDefaults`.

## collision_query

Needs world restore. Input 64 bytes. Output 64 bytes.

### Input

| Offset | Type | Field |
|-------:|------|-------|
| 0 | f32 | a.x |
| 4 | f32 | a.y |
| 8 | f32 | b.x |
| 12 | f32 | b.y |
| 16 | i16 | w1 |
| 18 | i16 | h1 |
| 20 | i16 | w2 |
| 22 | i16 | h2 |
| 24 | i32 | tile_i |
| 28 | i32 | tile_j |
| 32 | u8 | ignore_tiles |
| 33 | u8 | include_slopes |
| 34 | i16 | drown_w |
| 36 | i16 | drown_h |
| 40 | f32 | drown_grav |
| 44 | f32 | laser_width |
| 48 | f32 | laser_max |
| 52 | f32 | laser_dir.x |
| 56 | f32 | laser_dir.y |
| 60 | u8[4] | reserved |

### Output

| Offset | Type | Function | Field |
|-------:|------|----------|-------|
| 0 | u8 | can_hit | value |
| 1 | u8 | can_hit_line | value |
| 2 | u8 | empty_tile | value |
| 3 | u8 | solid_tiles | value |
| 4 | u8 | drown_collision | value |
| 5 | u8 | collision_up | Collision.up after TileCollision(a,b,w1,h1) |
| 6 | u8 | collision_down | Collision.down |
| 7 | u8 | threw | 1 on IndexOutOfRange or NullReference |
| 8 | f32 | laser_scan | sample 0 |
| 12 | f32 | laser_scan | sample 1 |
| 16 | f32 | laser_scan | sample 2 |
| 20 | u8[44] | pad | zero |

`LaserScan` always writes 3 samples.

## tile_query

Needs world restore. Input 16 bytes. Output 32 bytes.

### Input

| Offset | Type | Field |
|-------:|------|-------|
| 0 | i32 | x |
| 4 | i32 | y |
| 8 | i32 | fluff (`WorldGen.InWorld`) |
| 12 | u8 | no_doors (`WorldGen.SolidTile`) |
| 13 | u8[3] | reserved |

### Output

| Offset | Type | Function | Field |
|-------:|------|----------|-------|
| 0 | u8 | solid_tile | value |
| 1 | u8 | solid_tile2 | value |
| 2 | u8 | in_world | value |
| 3 | u8 | tile_empty | value |
| 4 | u8 | player_los | value |
| 5 | u8 | threw | 1 on bounds throw |
| 8 | u16 | tile_type | `TileTypeData` |
| 10 | u16 | wall_type | `WallTypeData` |
| 12 | u8 | liquid_amount | `LiquidData.Amount` |
| 13 | u8 | liquid_flags | `LiquidData` flags |
| 14 | u8 | visibility | `TileWallBrightnessInvisibilityData` |
| 15 | u8 | get_tile_safely | HasTile |
| 16 | i16 | state_frame_x | `TileWallWireStateData.TileFrameX` |
| 18 | i16 | state_frame_y | `TileWallWireStateData.TileFrameY` |
| 20 | i32 | state_bits | `TileWallWireStateData` bitpack |
| 24 | u16 | get_tile_safely | type |
| 26 | u16 | get_tile_safely | wall |
| 28 | u8[4] | pad | zero |

Five-array field reads run only when `WorldGen.InWorld(x,y)` is true.

## npc_helper

Needs world restore (engine boot plus checkpoint). Input 64 bytes. Output 48 bytes.

### Input

| Offset | Type | Field |
|-------:|------|-------|
| 0 | f32 | npc.x |
| 4 | f32 | npc.y |
| 8 | i16 | npc.width |
| 10 | i16 | npc.height |
| 12 | i16 | npc.type |
| 14 | i16 | count_type |
| 16 | f32 | dest.x |
| 20 | f32 | dest.y |
| 24 | f32 | player0.x |
| 28 | f32 | player0.y |
| 32 | f32 | player1.x |
| 36 | f32 | player1.y |
| 40 | u8 | player0.active |
| 41 | u8 | player1.active |
| 42 | u8 | face_target |
| 43 | u8 | npc.active |
| 44 | i32 | extra npc type (slot 1) |

`DistanceFrom` is `Entity.Distance`. Slot fields are written then restored.
`SetDefaults` is not called.

### Output

| Offset | Type | Function | Field |
|-------:|------|----------|-------|
| 0 | f32 | direction_to | x |
| 4 | f32 | direction_to | y |
| 8 | f32 | distance_from | value |
| 12 | i32 | count_npcs | value |
| 16 | u8 | any_npcs | value |
| 18 | i16 | target_closest | NPC.target |
| 20 | i32 | get_target_data | Type |
| 24 | f32 | get_target_data | Position.x |
| 28 | f32 | get_target_data | Position.y |
| 32 | i32 | get_target_data | Width |
| 36 | i32 | get_target_data | Height |
| 40 | i32 | target_closest | NPC.direction |
| 44 | u8[4] | pad | zero |

## player_helper

Needs world restore. Input 48 bytes. Output 32 bytes.

### Input

| Offset | Type | Field |
|-------:|------|-------|
| 0 | i32 | grab item type |
| 4 | u8 | goldRing |
| 5 | u8 | manaMagnet |
| 6 | u8 | lifeMagnet |
| 7 | u8 | treasureMagnet |
| 8 | u8 | difficulty (0..2) |
| 12 | i32 | mana amount |
| 16 | u8 | pay |
| 20 | f32 | manaCost |
| 24 | i32 | statMana |
| 28 | f32 | vel.Y |
| 32 | f32 | gravity |
| 36 | f32 | maxFallSpeed |
| 40 | f32 | gravDir |
| 44 | i32 | weapon item type |

Gravity helpers isolate `Player.Update` fall math:

```
velY += gravity;
if (velY > maxFallSpeed) velY = maxFallSpeed;
```

and the `gravDir` form `velY += gravity * gravDir` with a signed clamp.
`CheckMana` arithmetic is `cost = (int)((float)amount * manaCost)` without
`QuickMana`. `GetItemGrabRange` and `GetWeaponDamage` call the real methods
on a constructed `Player` and `Item.SetDefaults` for the fixture item only.

### Output

| Offset | Type | Function | Field |
|-------:|------|----------|-------|
| 0 | i32 | get_item_grab_range | value |
| 4 | i32 | check_mana | cost |
| 8 | u8 | check_mana | ok |
| 12 | i32 | check_mana | mana_after |
| 16 | f32 | apply_gravity | value |
| 20 | f32 | apply_gravity_dir | value |
| 24 | i32 | get_weapon_damage | value |
| 28 | u8[4] | pad | zero |
