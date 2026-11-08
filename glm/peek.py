import json, glob, os, sys
for L in ["dust", "liquid", "chest", "gore"]:
    fs = sorted(glob.glob(os.path.expanduser(f"~/luminite-anvil/glm-claude/projects/*glm-{L}/*.jsonl")), key=os.path.getmtime)
    if not fs:
        print("==", L, "no transcript"); continue
    out = []
    for l in open(fs[-1]):
        try: d = json.loads(l)
        except Exception: continue
        if d.get("type") != "assistant": continue
        for c in d.get("message", {}).get("content", []):
            if c.get("type") == "tool_use":
                out.append("TOOL " + json.dumps(c.get("input"))[:160])
            elif c.get("type") == "text" and c["text"].strip():
                out.append("TEXT " + c["text"].strip().replace("\n", " ")[:160])
    print("==", L, len(out), "steps")
    print("\n".join(out[-int(sys.argv[1]) if len(sys.argv) > 1 else -4:]))
