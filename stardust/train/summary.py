"""summary.py RUN [buckets]: learning curve buckets from runs/RUN/log.jsonl."""
import json
import statistics as s
import sys

L = [json.loads(l) for l in open(f"runs/{sys.argv[1]}/log.jsonl")]
nb = int(sys.argv[2]) if len(sys.argv) > 2 else 6
step = max(1, len(L) // nb)
print(sys.argv[1], "updates", len(L))
for i in range(0, len(L), step):
    W = [x for x in L[i:i + step] if "kills" in x]
    if not W:
        continue
    f = lambda k, d=2: round(s.mean(x[k] for x in W), d)
    print(f"{L[i]['env_steps']:>11,} sps {f('sps',0):>7} ent {f('entropy')} ret {f('ret')} "
          f"kills {f('kills')} hits {f('hits')} len {f('len',0)} err {f('err_rate')}")
