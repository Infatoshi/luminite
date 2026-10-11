"""boss_trace.py RUN SLOT [FIELDS]: does a boss fixture really reach its phases and death?

Prints, from the oracle statelog of statelog-dev runs/RUN (or pending/RUN),
the boss slot's phase fields (default ai[0..3]), life, type and active
changes, every NPC.downed* / Main.hardMode False -> True flip, and the
count of item spawns. PER=n (default 6) caps repeats of one field.

  uv run -q --no-project python scripts/boss_trace.py gpb-eoc 0 'ai\\[0\\]'
"""
import os
import re
import subprocess
import sys

D = os.environ.get("STATELOG_DEV", os.path.expanduser("~/dev/luminite/out/cs/statelog-dev"))
SL = os.path.join(os.path.dirname(os.path.abspath(__file__)), "statelog.py")


def main():
    run, slot = sys.argv[1], sys.argv[2]
    fields = sys.argv[3] if len(sys.argv) > 3 else r"ai\[[0-3]\]"
    per = int(os.environ.get("PER", "6"))
    d = os.path.join(D, "runs", run)
    if not os.path.isdir(d):
        d = os.path.join(D, "pending", run)
    ticks = [l.split("=")[1].strip() for l in open(os.path.join(d, "run.conf"))
             if l.startswith("ticks")][0]
    out = subprocess.run(["uv", "run", "-q", "--no-project", "--with", "zstandard", "python", SL,
                          "show", os.path.join(d, "statelog"), "0-" + ticks],
                         capture_output=True, text=True).stdout
    pat = re.compile(r"npc\[(%s)\]\.(%s|active|type|life):" % (slot, fields))
    flag = re.compile(r"NPC\.downed\w*: False|hardMode: False")
    item = re.compile(r"Main\.item\[\d+\]\.type: 0 -> ")
    tick, seen, items = 0, {}, 0
    for line in out.splitlines():
        if line.startswith("tick "):
            tick = int(line.split()[1].rstrip(":"))
            continue
        if item.search(line):
            items += 1
        m = pat.search(line)
        if m or flag.search(line):
            key = line.split(":")[1] if m else line
            seen[key] = seen.get(key, 0) + 1
            if seen[key] <= per:
                print(tick, line.strip())
    print("items", items)


if __name__ == "__main__":
    main()
