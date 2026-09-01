# Type D fuzz harness

Oracle echo server plus native generator, echo, and compare. The F stream
proves a pure-function group equal element-wise over a seeded corpus.

## Commands

From `hellstone/` after the integrator adds `include fuzz.mk` to
`hellstone/Makefile`:

```
make -C hellstone fuzz GROUP=numeric
make -C hellstone fuzz-gen GROUP=collision_tile
make -C hellstone fuzz-oracle GROUP=collision_tile
```

Until that include lands, build the C tools with the Makefile flags:

```
cc -std=c11 -O2 -Wall -Wextra -Wpedantic -Wshadow -Wconversion \
  -Wno-unused-parameter -ffp-contract=off -Iinclude -Werror \
  -o ../out/hellstone/fuzz_gen tests/fuzz_gen.c -lm
```

Oracle (from the snapshot root):

```
/home/infatoshi/dotnet/dotnet build \
  cs/tModLoader/src/tModLoader/Terraria/Terraria.csproj \
  -c Release --nologo -v minimal /p:BuildTasksTaskFactory=
```

Run, from `cs/tModLoader/src/tModLoader/Terraria/bin/Release/net8.0`:

```
TMPDIR=<abs tmp> MONOMOD_HelperDropPath=<abs tmp> \
  /home/infatoshi/dotnet/dotnet tModLoader.dll --luminite-fuzz \
  --conf ABS --output ABS
```

Config keys: `group`, `input`, `output`, optional `world` (checkpoint
directory). Unknown keys fail closed. `numeric` needs no world. Every other
group requires `world` and restores it with `Main.dedServ = true`. Restore
does not call `SetDefaults` and does not repair state.

## Native status

`fuzz_echo` implements `numeric` only. Any other group exits nonzero with
`fuzz_echo: group '<name>' is unimplemented`.

`fuzz_compare` walks the output records. On the first mismatch it prints
record index, function, field, expected bits, actual bits, and the input
record, then exits nonzero.

## Layout

Record layouts live in `FORMAT.md`. Shared C constants live in
`hellstone/tests/fuzz_format.h`.
