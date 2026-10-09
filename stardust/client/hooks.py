"""Hook the arena driver (LuminiteArena.cs) into the copied LuminiteClient.cs
and Main.cs of the arena work dir.
Usage: hooks.py TERRARIA_SOURCE_DIR"""
import sys
d = sys.argv[1]
p = d + "/LuminiteClient.cs"
s = open(p).read()


def once(old, new):
    global s
    assert s.count(old) == 1, f"pattern count {s.count(old)}: {old[:70]!r}"
    s = s.replace(old, new, 1)


once("\t\tvar kv = ParseFlat(File.ReadAllText(ConfPath));\n",
     "\t\tvar kv = ParseFlat(File.ReadAllText(ConfPath));\n\t\tLuminiteArena.Configure(kv);\n")
once("\t\t_rand = new ClientRand(null);\n\t\tCopyRand(Main.rand, _rand);\n",
     "\t\tLuminiteArena.Start();\n\t\t_rand = new ClientRand(null);\n\t\tCopyRand(Main.rand, _rand);\n"
     "\t\tif (LuminiteArena.On)\n\t\t\tCopyRand(new UnifiedRandom(LuminiteArena.Seed), _rand);\n")
once("\t\tint i = _done;\n\t\tvar a = _actions[i];\n",
     "\t\tint i = _done;\n\t\tif (LuminiteArena.On)\n\t\t\t_actions[i] = LuminiteArena.Act(i);\n\t\tvar a = _actions[i];\n")
once("\t\t_done++;\n\t\tCapture();\n",
     "\t\t_done++;\n\t\tif (LuminiteArena.After(_done))\n\t\t\t_ticks = _done;\n\t\tCapture();\n")
open(p, "w").write(s)
print("hooked", p)

# Critters out right after NPC.SpawnNPC (tick_in_world.c
# arena_despawn_critters), before the client's bestiary / found-NPC scans.
p = d + "/Main.cs"
s = open(p).read()
once("\t\t\ttry {\n\t\t\t\tNPC.SpawnNPC();\n\t\t\t}\n\t\t\tcatch {\n\t\t\t}\n",
     "\t\t\ttry {\n\t\t\t\tNPC.SpawnNPC();\n\t\t\t}\n\t\t\tcatch {\n\t\t\t}\n\t\t\tLuminiteArena.Despawn();\n")
open(p, "w").write(s)
print("hooked", p)
