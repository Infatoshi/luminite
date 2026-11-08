"""Point an unpacked golden set at its own absolute location.

usage: python3 -I relocate.py GOLDEN_DIR

The oracle wrote absolute paths into every checkpoint manifest (chunk_store)
and every tape.json (input, tape). This rewrites them to GOLDEN_DIR and
writes runs/<name>/c.conf, the tick_tape conf for each run. Digests do not
cover these paths, so the oracle's recorded digests stay valid.
"""
import json
import os
import sys

root = os.path.abspath(sys.argv[1])
store = os.path.join(root, "store")


def rewrite(path, fn):
    with open(path) as f:
        doc = json.load(f)
    fn(doc)
    with open(path, "w") as f:
        json.dump(doc, f, separators=(",", ":"))


def set_store(doc):
    doc["chunk_store"] = store


n_manifest = 0
for dp, _, fns in os.walk(root):
    if "manifest.json" in fns:
        rewrite(os.path.join(dp, "manifest.json"), set_store)
        n_manifest += 1

runs = sorted(os.listdir(os.path.join(root, "runs")))
for name in runs:
    run = os.path.join(root, "runs", name)
    with open(os.path.join(run, "golden.json")) as f:
        meta = json.load(f)

    def set_paths(doc, meta=meta):
        doc["input"] = os.path.join(root, meta["input"])
        doc["tape"] = os.path.join(root, meta["tape"])

    rewrite(os.path.join(run, "tape", "tape.json"), set_paths)
    with open(os.path.join(run, "c.conf"), "w") as f:
        f.write("tape = %s\n" % os.path.join(run, "tape"))
        for key, value in meta.get("conf", {}).items():
            f.write("%s = %s\n" % (key, value))
print("relocated %d manifests, %d runs under %s" % (n_manifest, len(runs), root))
