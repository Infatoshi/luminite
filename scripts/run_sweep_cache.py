#!/usr/bin/env python3
"""run_sweep_cache.py: the file-coverage cache behind run-sweep.sh --changed.

A replay with the --coverage tick_tape records which port objects executed
(gcda arc counters, scripts/gcda_touched.py). Each executed object brings
its .c and every header or .inc its .d file lists. A run's cache entry holds
its table row, its recording stamp and the SHA-256 of every file in that
closure plus the global set (Makefile, tick.mk, tests/tick_tape.c and its
headers, the compiler version).

Soundness: a run can only change if code it executes changes. If none of
the files it executed (with their headers) changed, its control flow and
data are the same up to the first point where it would enter other code,
so it never reaches the changed files either. Any change to the build, the
harness main, or the run's recording forces a replay.

  hashes HELLSTONE OBJDIR OUT        sha of every file the .d files name,
                                     the .c files, and the global set
  record RUN COVROOT OBJDIR HASHES CACHEDIR STAMP ROW
                                     write CACHEDIR/RUN.map and RUN.fns
                                     (executed functions: source, name)
  fns COVROOT OBJDIR OUT             write just the executed-function list
  select HASHES CACHEDIR STAMPS      for each "RUN STAMP" line of STAMPS:
                                     "reuse RUN<TAB>ROW" or "replay RUN SECS"
"""
import hashlib
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gcda_touched import gcno_functions, touched, touched_idents  # noqa: E402

# The replay harness and the light-map check it runs on light recordings.
GLOBAL = ["Makefile", "tick.mk", "tests/tick_tape.c", "../scripts/tape-replay.sh", "../scripts/light-check.sh", "../scripts/light-check.py", "../cs/client-mod/lightlog.py"]


def sha(path):
    h = hashlib.sha256()
    try:
        with open(path, "rb") as f:
            for chunk in iter(lambda: f.read(1 << 20), b""):
                h.update(chunk)
    except OSError:
        return "missing"
    return h.hexdigest()


def deps_of(dfile):
    """Prerequisites of a make .d file (first rule only)."""
    try:
        text = open(dfile).read().replace("\\\n", " ")
    except OSError:
        return []
    line = text.split("\n", 1)[0]
    if ":" not in line:
        return []
    return line.split(":", 1)[1].split()


def tick_tape_deps(hs, tool="tick_tape"):
    """Headers tests/TOOL.c includes (cc -MM, as the build sees them)."""
    main_c = "tests/%s.c" % tool
    try:
        out = subprocess.run(["cc", "-MM", "-Iinclude", "-Isrc/tick", "-Isrc/collision",
                              "-Isrc/world", main_c],
                             cwd=hs, capture_output=True, text=True, check=True).stdout
    except (OSError, subprocess.CalledProcessError):
        return [main_c]
    out = out.replace("\\\n", " ")
    return out.split(":", 1)[1].split() if ":" in out else [main_c]


def cmd_hashes(hs, objdir, out_path, tools="tick_tape"):
    """TOOLS (comma list, default tick_tape): the harness mains whose
    source and headers count as global (accept-sweep: tick_accept,tick_tape)."""
    tool_files = set()
    for t in tools.split(","):
        tool_files.add("tests/%s.c" % t)
        tool_files.update(tick_tape_deps(hs, t))
    files = set(GLOBAL) | tool_files
    for dp, _, fs in os.walk(objdir):
        for fn in fs:
            if fn.endswith(".d"):
                files.update(deps_of(os.path.join(dp, fn)))
    try:
        cc = subprocess.run(["cc", "--version"], capture_output=True, text=True).stdout.split("\n")[0]
    except OSError:
        cc = "?"
    glob = hashlib.sha256(cc.encode())
    for g in sorted(set(GLOBAL) | tool_files):
        glob.update(g.encode() + b"\0" + sha(os.path.join(hs, g)).encode())
    with open(out_path, "w") as f:
        f.write("@global\t%s\n" % glob.hexdigest())
        for p in sorted(files):
            f.write("%s\t%s\n" % (p, sha(os.path.join(hs, p))))


def load_hashes(path):
    h = {}
    for line in open(path):
        k, v = line.rstrip("\n").split("\t", 1)
        h[k] = v
    return h


def cmd_record(run, covroot, objdir, hashes_path, cachedir, stamp, row):
    h = load_hashes(hashes_path)
    objdir = os.path.abspath(objdir)
    base = covroot + objdir
    closure = set()
    funcs = set()
    for dp, _, fs in os.walk(base):
        for fn in fs:
            if not fn.endswith(".gcda"):
                continue
            ids = touched_idents(os.path.join(dp, fn))
            if not ids and not touched(os.path.join(dp, fn)):
                continue
            rel_d = os.path.relpath(os.path.join(dp, fn[:-5] + ".d"), base)
            names = gcno_functions(os.path.join(objdir, rel_d[:-2] + ".gcno"))
            for i in ids:
                if i in names:
                    funcs.add("%s\t%s" % (names[i][1], names[i][0]))
            deps = deps_of(os.path.join(objdir, rel_d))
            if not deps:
                deps = [rel_d[:-2] + ".c"]
            closure.update(deps)
    os.makedirs(cachedir, exist_ok=True)
    tmp = os.path.join(cachedir, run + ".map.tmp")
    with open(tmp, "w") as f:
        f.write("row\t%s\n" % row)
        f.write("stamp\t%s\n" % stamp)
        f.write("@global\t%s\n" % h.get("@global", "?"))
        for p in sorted(closure):
            f.write("%s\t%s\n" % (p, h.get(p, "missing")))
    # The executed functions (source, name), for scripts/coverage-map.py.
    with open(tmp + "f", "w") as f:
        f.writelines(x + "\n" for x in sorted(funcs))
    os.replace(tmp + "f", os.path.join(cachedir, run + ".fns"))
    os.replace(tmp, os.path.join(cachedir, run + ".map"))


def executed_functions(covroot, objdir):
    objdir = os.path.abspath(objdir)
    base = covroot + objdir
    funcs = set()
    for dp, _, fs in os.walk(base):
        for fn in fs:
            if not fn.endswith(".gcda"):
                continue
            ids = touched_idents(os.path.join(dp, fn))
            if not ids:
                continue
            rel = os.path.relpath(os.path.join(dp, fn[:-5]), base)
            names = gcno_functions(os.path.join(objdir, rel + ".gcno"))
            for i in ids:
                if i in names:
                    funcs.add("%s\t%s" % (names[i][1], names[i][0]))
    return funcs


def cmd_fns(covroot, objdir, out):
    funcs = executed_functions(covroot, objdir)
    with open(out + ".tmp", "w") as f:
        f.writelines(x + "\n" for x in sorted(funcs))
    os.replace(out + ".tmp", out)


def cmd_select(hashes_path, cachedir, stamps_path):
    h = load_hashes(hashes_path)
    for line in open(stamps_path):
        run, stamp, ticks = line.rstrip("\n").split(" ", 2)
        mp = os.path.join(cachedir, run + ".map")
        why = None
        row = None
        try:
            lines = open(mp).read().split("\n")
        except OSError:
            why = "no cache"
            lines = []
        for ln in lines:
            if not ln:
                continue
            k, v = ln.split("\t", 1)
            if k == "row":
                row = v
            elif k == "stamp":
                if v != stamp:
                    why = "re-recorded"
            elif h.get(k, "missing") != v:
                why = "changed " + k
                break
        secs = ticks
        if row:
            parts = row.split("\t")
            if len(parts) > 5 and parts[5].isdigit():
                secs = parts[5]
        if why is None and row is not None:
            print("reuse %s\t%s" % (run, row))
        else:
            print("replay %s %s %s" % (run, secs, why or "no row"))


def main():
    cmd = sys.argv[1]
    if cmd == "hashes":
        cmd_hashes(*sys.argv[2:6])
    elif cmd == "record":
        cmd_record(*sys.argv[2:9])
    elif cmd == "fns":
        cmd_fns(*sys.argv[2:5])
    elif cmd == "select":
        cmd_select(*sys.argv[2:5])
    else:
        sys.exit("unknown command " + cmd)


if __name__ == "__main__":
    main()
