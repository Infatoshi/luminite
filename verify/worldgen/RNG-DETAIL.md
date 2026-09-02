# RNG detail traces (opt-in)

Per-draw JSONL for one worldgen pass. Off unless the keys below are set.
Block sidecar digests are unchanged: detail writes after the existing
trace wrapper records the call.

## Oracle (C#)

Config keys, read next to `rng_trace_directory` in `LuminiteWorldGenOracle.cs`:

```
rng_trace_directory = /absolute/dir
rng_trace_block_calls = 4096
rng_trace_detail_pass = 29
rng_trace_detail_lo = 12509100
rng_trace_detail_hi = 12560000
```

All three `rng_trace_detail_*` keys must be set together. Output is
`<rng_trace_directory>/detail-p<id>.jsonl`, one line per gen draw in
`[lo, hi]`.

Capture used for pass 29 Underworld, seed 12345 standard, boundaries
`[29, 30)`:

```
cd cs/tModLoader/src/tModLoader/Terraria/bin/Release/net8.0
TMPDIR=<abs tmp> MONOMOD_HelperDropPath=<abs tmp> \
  /home/infatoshi/dotnet/dotnet tModLoader.dll \
  --luminite-worldgen suffix \
  --conf <abs>/out/cs/rng-detail/suffix-p029.conf \
  --output <abs>/out/cs/rng-detail/suffix-p029
```

`suffix-p029.conf` sets `input` to capture-a `b029`, `start = 29`,
`end = 30`, `rng_trace_directory` to this snapshot's `out/cs/rng-detail`,
and the detail window `[12509100, 12560000]`. Do not write into
`out/cs/schema-v2-20260827/standard/capture-a` or `sidecars-a`.

## Native

At process start, set `TR_WG_RNG_DETAIL=lo,hi,path`. No cost when unset.
The gen-stream wrapper in `hellstone/src/rng/rng_stream.c` writes one JSON
object per draw. `tr_wg_rng_scope("Name")` at the entry of Underworld,
HellFort, AddHellHouses, GrowTreeWithSettings, RangeFrame, TileFrame, and
SquareTileFrame fills `scope`.

```
TR_WG_RNG_DETAIL=12509100,12560000,<abs>/out/hellstone/rng-detail/native-detail-p029.jsonl \
  make -C hellstone accept-fast ACCEPT_CONF=<abs>/out/hellstone/accept/pass029-standard.conf
```

Or the focused unit:

```
TR_WG_RNG_DETAIL=12509100,12560000,<abs>/out/hellstone/rng-detail/native-detail-p029.jsonl \
  /tmp/p029_underworld_test
```

## First divergent line

Window `[12509100, 12560000]`. Sidecar blocks matched through block 3053
(draw 12509183). First call mismatch was draw 12510440 inside HellFort:

Oracle (`out/cs/rng-detail/detail-p029.jsonl`):

```
{"draw":12510440,"draw_lo":12510440,"draws":1,"method":"Next(min,max)","arg0":1023,"arg1":1031,"result":1030,"result_bits":"0000000000000406","frames":["Terraria.LuminiteRngTrace.WriteGenDetail","Terraria.Utilities.UnifiedRandom.Next","Terraria.WorldGen.HellFort","Terraria.WorldGen.AddHellHouses","Terraria.WorldGen+<>c.<AddGenPasses>b__294_27","Terraria.GameContent.Generation.PassLegacy.ApplyPass"]}
```

Native, before the HellFort `Next(3)` fix: extra `Next(max)` with
`arg0=3` at the same draw, `scope=HellFort`. C# `WorldGen.cs` 20732
only draws `Next(3)` when `num27 < 4 && array5[num27+1,num28]`. Native
had drawn it on every room cell.

After moving that `Next(3)` behind the neighbor check, gen_draws and
gen_state match sidecar `p029.json`: 12694925 / `27bb1542899e36de`.
The remaining isolated matcher miss is `Main.chest` (schema invariant
vs b029 empty / b030 9 objects), not the draw stream.
