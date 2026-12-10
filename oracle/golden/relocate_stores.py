"""Point unpacked checkpoint manifests at the chunk stores under this repo.

usage: python3 -I relocate_stores.py REPO_ROOT DIR...

The oracle recorded each manifest's chunk_store as an absolute path on the
host that captured it (".../out/cs/..."). For every manifest.json under the
given DIRs whose chunk_store lies outside REPO_ROOT, this rewrites it to the
same path below REPO_ROOT/out when that directory exists. chunk_store is not
part of any checkpoint digest.
"""
import json
import os
import sys

root = os.path.abspath(sys.argv[1])
changed = 0
for top in sys.argv[2:]:
    for dp, _, fns in os.walk(os.path.join(root, top)):
        if "manifest.json" not in fns:
            continue
        p = os.path.join(dp, "manifest.json")
        with open(p, encoding="utf-8") as f:
            text = f.read()
        doc = json.loads(text)
        old = doc.get("chunk_store")
        if not old or old.startswith(root + "/") or "/out/" not in old:
            continue
        new = os.path.join(root, "out", old.split("/out/", 1)[1])
        if not os.path.isdir(new):
            continue
        with open(p, "w", encoding="utf-8") as f:
            f.write(text.replace(json.dumps(old), json.dumps(new), 1))
        changed += 1
print("relocated chunk_store in %d manifests" % changed)
