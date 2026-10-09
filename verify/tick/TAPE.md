# Tick action tape

One line per tick. ASCII. No header row. Comments start with `#`. Blank lines are ignored.

```
tick, keys, mouse_x, mouse_y, mouse_left, mouse_right, selected_item
```

`tick` is a 0-based integer. Lines may skip ticks. A missing tick repeats the previous applied line. If the file is empty or the `tape` config key is omitted, every tick is idle.

`keys` is a `+`-joined set. Empty means no keys. Unknown names fail closed. Allowed names:

| Name | Player / Main field |
|------|---------------------|
| left | `Player.controlLeft` |
| right | `Player.controlRight` |
| up | `Player.controlUp` |
| down | `Player.controlDown` |
| jump | `Player.controlJump` |
| use | `Player.controlUseItem` |
| interact | `Player.controlUseTile` |
| grapple | `Player.controlHook` |
| hotbar1 | `Player.selectedItem = 0` |
| hotbar2 | `Player.selectedItem = 1` |
| hotbar3 | `Player.selectedItem = 2` |
| hotbar4 | `Player.selectedItem = 3` |
| hotbar5 | `Player.selectedItem = 4` |
| hotbar6 | `Player.selectedItem = 5` |
| hotbar7 | `Player.selectedItem = 6` |
| hotbar8 | `Player.selectedItem = 7` |
| hotbar9 | `Player.selectedItem = 8` |
| hotbar10 | `Player.selectedItem = 9` |

Numeric columns:

| Column | Field |
|--------|-------|
| mouse_x | `Main.mouseX` (int) |
| mouse_y | `Main.mouseY` (int) |
| mouse_left | `Main.mouseLeft`; also `Player.controlUseItem` when 1 |
| mouse_right | `Main.mouseRight`; also `Player.controlUseTile` when 1 |
| selected_item | `Player.selectedItem` (inventory slot). `hotbarN` overrides this slot when present |

`mouse_left` and `mouse_right` are `0` or `1`.

The oracle writes these fields on `Main.player[Main.myPlayer]` and the matching `PlayerInput.Triggers.Current` flags (`Left`, `Right`, `Up`, `Down`, `Jump`, `Grapple`, `MouseLeft`, `MouseRight`, `Hotbar1`..`Hotbar10`). It does not call UI, menus, or `PlayerInput.UpdateInput`. `Player.Update` resets local controls, so the tape also sets `Player.isControlledByFilm` for the duration of `Main.DoUpdateInWorld` so those fields are not wiped. The flag is cleared before capture.

Example: hold right for two ticks, then jump.

```
0, right, 0, 0, 0, 0, 0
1, right, 0, 0, 0, 0, 0
2, jump, 0, 0, 0, 0, 0
```

<!-- ai: Claude -->
## NPC aim and harness directives (oracle strip 0093)

`npcN` in both mouse columns (N 0..199) aims at `Main.npc[N].Center` each
tick: before the tick's input is applied, the mouse is set to
`(int)Center.X, (int)Center.Y` as the NPC stands then (full mode then
subtracts `Main.screenPosition` as for numeric mouse values). If the NPC is
inactive, the last aim is kept; the first fallback is the player's center.
The input event reads `mouse npcN`.

A line `@T npc[N].life = V` is a one-shot harness set, not input: before tape
tick T (the same 0-based index as action lines) `Main.npc[N].life = V`. The
NPC must be active then, or the run fails. It logs a `harness` event. It is
for kills whose parts spawn during the tape and so cannot be set by the
scenario (Golem's head, slot 3, spawns on tick 1).

```
# Golem: head to 100 life, shoot it, then the body
@2 npc[3].life = 100
0, hotbar4, npc3, npc3, 0, 0, 3
4, use, npc3, npc3, 0, 0, 3
200, use, npc0, npc0, 0, 0, 3
```
<!-- /ai -->
