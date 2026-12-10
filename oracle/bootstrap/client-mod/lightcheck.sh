#!/usr/bin/env bash
# lightcheck.sh NAME ORACLE_RUN_DIR: client run (llvmpipe) on the oracle run's conf, then light diff
# (S/P/B), world RNG verdict and state groups outside ${IGNORE:-ignore-presentation-0088.re}.
S=$(cd "$(dirname "$0")" && pwd)  # sources: oracle/bootstrap/client-mod in the repo
export S
cd ${CLIENT_MOD_WORK:-${LUMINITE_ROOT:-$HOME/dev/luminite}/out/client-mod}
N=$1; B=$2
TIMEOUT=${TIMEOUT:-2400} $S/run.sh $N $B > logs/$N.out 2>&1; tail -1 logs/$N.out
for s in S P B; do uv run -q --offline --no-project --with zstandard --with numpy python $S/lightlog.py diff $B/statelog runs/$N/statelog --stage $s | grep -E "^(records differing|cosmetic-stream)" | sed "s/^/$s: /"; done
$S/analyze.sh $N $B/statelog > /dev/null
grep -v "^ *[0-9]" logs/an-$N-rng.txt | sed -n 2,2p
python3 - $N <<'PY'
import re, sys
pat = re.compile("|".join(l.strip() for l in open(__import__("os").environ["S"] + "/" + __import__("os").environ.get("IGNORE", "ignore-presentation-0091.re")) if l.strip() and not l.lstrip().startswith("#")))
n = 0
for line in open(f"logs/an-{sys.argv[1]}-fd.txt"):
    f = line.split()
    if len(f) >= 4 and f[0].startswith("t") and f[0][1:].isdigit() and not pat.search(f[3].replace("[*]", "[0]")):
        print(line.rstrip()[:180]); n += 1
print("state groups outside presentation:", n)
PY
