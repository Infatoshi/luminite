import json, glob, os, re
from datetime import datetime
def ts(s): return datetime.fromisoformat(s.replace("Z","+00:00")).timestamp()
def cat(inp):
    c = json.dumps(inp)
    if "run-sweep" in c: return "sample sweep"
    if "make" in c and "test" in c: return "make test"
    if "full_cpu" in c or "build_cpu" in c: return "attribution tool"
    if re.search(r'"command"', c) and re.search(r'\b(rg|grep|sed -n|cat|head|tail|wc|ls|git (log|diff|status|show))\b', c): return "read/search (shell)"
    if "file_path" in c and "old_string" in c: return "edit"
    if "file_path" in c: return "read file"
    if "command" in c and "git commit" in c: return "commit"
    return "other shell" if "command" in c else "other"
for L in ["dust","chest","gore","liquid"]:
    files = glob.glob(os.path.expanduser(f"~/luminite-anvil/glm-claude/projects/*glm-{L}/*.jsonl"))
    tool, model = {}, 0.0
    total = 0.0
    for f in files:
        ev = []
        for l in open(f):
            try: d = json.loads(l)
            except: continue
            if "timestamp" not in d: continue
            ev.append(d)
        pend = {}
        last_result_t = None
        t0 = t1 = None
        for d in ev:
            t = ts(d["timestamp"]); t0 = t if t0 is None else t0; t1 = t
            m = d.get("message", {})
            if d.get("type") == "assistant":
                if last_result_t is not None:
                    model += max(0, t - last_result_t); last_result_t = None
                for c in m.get("content", []) if isinstance(m.get("content"), list) else []:
                    if c.get("type") == "tool_use": pend[c["id"]] = (t, cat(c.get("input")))
            elif d.get("type") == "user":
                for c in m.get("content", []) if isinstance(m.get("content"), list) else []:
                    if c.get("type") == "tool_result" and c.get("tool_use_id") in pend:
                        st, k = pend.pop(c["tool_use_id"])
                        tool[k] = tool.get(k, 0) + (t - st)
                        last_result_t = t
        if t0: total += t1 - t0
    ttot = sum(tool.values())
    print(f"== {L}: wall {total/60:.0f} min, model {model/60:.0f} min ({100*model/max(total,1):.0f}%), tools {ttot/60:.0f} min")
    for k, v in sorted(tool.items(), key=lambda x: -x[1]):
        print(f"   {v/60:6.1f} min  {k}")
