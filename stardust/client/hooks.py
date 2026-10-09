"""Hook the arena driver (LuminiteArena.cs) into a copied LuminiteClient.cs.
Usage: hooks.py PATH_TO_COPIED_LuminiteClient.cs"""
import sys
p = sys.argv[1]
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
