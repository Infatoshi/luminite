#!/usr/bin/env python3
"""Garbage collector for the tick fixture cache and lane build trees.

Dry run by default: every action prints what it would do and how much it
would free. Nothing is removed without --apply, and nothing is removed
without a verified archive (zstd -t) except build dirs, which are
rebuildable.

Layout it understands (all under <root>/out):
  cs/tick/<lane>-v1/<fixture>/{before,after}            old step layout
  cs/tick/<lane>-v1/<fixture>/step/{before,after}       current step layout
  cs/tick/<lane>-v1/<fixture>/scenario/                 scenario capture
  cs/tick/<lane>-v1/<fixture>/{sections,manifest.json}  inline scenario capture
  agents/autopilot/promotions/<tree>/out/hellstone      per-tree build dir

A fixture is "referenced" when any conf, .mk, test or verify source names
a path inside it (regex out/cs/tick/...): in this checkout, on the branches
--ref-branch names (default main and statelog, via git grep), or in any
worktree under --lanes-dir (default ../luminite-lanes). Referenced step captures are
never touched. Lanes with a live tmux session or recent writes are idle
only after --idle-hours.

Actions:
  status      disk usage, biggest lanes, archive counts
  build-dirs  delete out/hellstone under idle promotion trees
  scenario    archive scenario captures (replay needs only step/)
  unref       archive whole fixture dirs no conf references
  dedupe      hardlink byte-identical files >= --link-min inside a lane
  trees       list promotion trees (size, tracked edits, unpromoted commits, age)
  retire      archive promotion trees into promotions/archive (commits in
              trees.git, untracked/ignored files minus build dirs in
              <tree>.extras.tar.zst), then remove them; without --tree only
              fully promoted, clean trees idle >= --tree-idle-days
  restore     unpack an archive made here back in place
  auto        build-dirs, scenario, unref, dedupe, retire until --target-free
              (defaults sized for the 200G btrfs image at out/cs/tick: act
              below 40G free, stop at 70G)

Archives are <fixture>.tar.zst or <fixture>/scenario.tar.zst, unpacked by
`zstd -dc X.tar.zst | tar -C <parent> -x` or `tick-gc.py restore X`.
Names in out/cs/tick/gc-keep.txt (a lane or promotion tree per line) are
never touched, whatever their age. Only one --apply run at a time (flock on
out/cs/tick/.gc.lock; never delete that file); dedupe records finished lanes in gc-state.json and
skips them until the lane changes (--rescan forces a rehash). The 4-GPU box runs
`auto --apply` hourly from cron.
"""

import argparse
import fcntl
import filecmp
import json
import hashlib
import os
import re
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_ROOT = os.path.dirname(HERE)

PROTECTED_TOP = {
    "store", "save", "tmp", "schema-v3", "census-v1", "step-v1", "tape-v1",
    "selftest-tick_codec", "scenario-slime",
}
PROTECTED_IN_LANE = {"store", "save", "tmp", "schema-v3", "schema-v2"}
REF_RE = re.compile(r"out/cs/tick/([A-Za-z0-9_.+@:~\[\]()-]+(?:/[A-Za-z0-9_.+@:~\[\]()-]+)*)")
TEXT_EXT = {".conf", ".mk", ".c", ".h", ".py", ".sh", ".json", ".txt", ".md", ".mak", ""}


def human(n):
    for unit in ("B", "K", "M", "G", "T"):
        if abs(n) < 1024 or unit == "T":
            return f"{n:.1f}{unit}" if unit != "B" else f"{int(n)}B"
        n /= 1024.0
    return f"{n:.1f}T"


def parse_size(s):
    m = re.fullmatch(r"(\d+(?:\.\d+)?)([KMGT]?)", s.upper())
    if not m:
        raise argparse.ArgumentTypeError(f"bad size {s!r}")
    return int(float(m.group(1)) * (1024 ** "BKMGT".index(m.group(2) or "B")))


def du(path):
    """Allocated bytes, hardlinks counted once."""
    total = 0
    seen = set()
    for dirpath, dirnames, filenames in os.walk(path):
        for name in filenames + dirnames:
            try:
                st = os.lstat(os.path.join(dirpath, name))
            except OSError:
                continue
            if st.st_nlink > 1:
                if st.st_ino in seen:
                    continue
                seen.add(st.st_ino)
            total += st.st_blocks * 512
    return total


def newest_mtime(path, depth=2):
    newest = 0
    try:
        newest = os.lstat(path).st_mtime
    except OSError:
        return 0
    if depth <= 0:
        return newest
    try:
        with os.scandir(path) as it:
            for e in it:
                try:
                    st = e.stat(follow_symlinks=False)
                except OSError:
                    continue
                newest = max(newest, st.st_mtime)
                if e.is_dir(follow_symlinks=False):
                    newest = max(newest, newest_mtime(e.path, depth - 1))
    except OSError:
        pass
    return newest


def tmux_sessions():
    try:
        out = subprocess.run(["tmux", "ls", "-F", "#{session_name}"],
                             capture_output=True, text=True, timeout=10)
    except (OSError, subprocess.TimeoutExpired):
        return set()
    if out.returncode != 0:
        return set()
    return set(out.stdout.split())


class GC:
    def __init__(self, args):
        self.args = args
        self.root = os.path.abspath(args.root)
        self.tick = os.path.join(self.root, "out", "cs", "tick")
        self.promotions = os.path.join(self.root, "out", "agents", "autopilot", "promotions")
        self.apply = args.apply
        self.freed = 0
        self.planned = 0
        self.sessions = tmux_sessions()
        self.now = time.time()
        self.idle_s = args.idle_hours * 3600
        self._refs = None
        self.log_path = os.path.join(self.tick, "gc.log")
        self.state_path = os.path.join(self.tick, "gc-state.json")
        self.keep = set(args.keep or [])
        keep_file = os.path.join(self.tick, "gc-keep.txt")
        try:
            with open(keep_file) as f:
                self.keep |= {l.strip() for l in f if l.strip() and not l.startswith("#")}
        except OSError:
            pass

    # ---------- helpers ----------
    def log(self, msg):
        line = f"{time.strftime('%Y-%m-%d %H:%M:%S')} {'APPLY' if self.apply else 'PLAN '} {msg}"
        print(line, flush=True)
        if self.apply:
            try:
                with open(self.log_path, "a") as f:
                    f.write(line + "\n")
            except OSError:
                pass

    def load_state(self):
        try:
            with open(self.state_path) as f:
                return json.load(f)
        except (OSError, ValueError):
            return {}

    def save_state(self, state):
        tmp = self.state_path + ".tmp"
        with open(tmp, "w") as f:
            json.dump(state, f, indent=0, sort_keys=True)
        os.replace(tmp, self.state_path)

    def free_bytes(self):
        """Free space of the tightest filesystem: out/cs/tick may be a loop or
        bind mount whose backing file lives on the repo's own disk."""
        return min(shutil.disk_usage(self.tick).free, shutil.disk_usage(self.root).free)

    def target_reached(self):
        return self.args.target_free and self.free_bytes() >= self.args.target_free

    def busy(self, name):
        """A lane or tree with a tmux session, or listed in gc-keep.txt, is live."""
        short = name[:-3] if name.endswith("-v1") else name
        if name in self.keep or short in self.keep:
            return True
        return name in self.sessions or short in self.sessions

    def idle(self, path, name):
        if self.busy(name):
            return False, "tmux session or gc-keep.txt"
        age = self.now - newest_mtime(path)
        if age < self.idle_s:
            return False, f"written {age / 3600:.1f}h ago"
        return True, ""

    def lanes(self):
        if not os.path.isdir(self.tick):
            return []
        names = []
        with os.scandir(self.tick) as it:
            for e in it:
                if not e.is_dir(follow_symlinks=False) or e.name in PROTECTED_TOP:
                    continue
                if not e.name.endswith("-v1"):
                    continue
                if self.args.lane and e.name not in self.args.lane and e.name[:-3] not in self.args.lane:
                    continue
                names.append(e.name)
        return sorted(names)

    def fixtures(self, lane):
        out = []
        with os.scandir(os.path.join(self.tick, lane)) as it:
            for e in it:
                if e.is_dir(follow_symlinks=False) and e.name not in PROTECTED_IN_LANE:
                    out.append(e.name)
        return sorted(out)

    def refs(self):
        """Set of tick-relative paths named anywhere a gate can read."""
        if self._refs is not None:
            return self._refs
        roots = [
            (os.path.join(self.root, "hellstone", "tick"), True),
            (os.path.join(self.root, "hellstone", "tests"), True),
            (os.path.join(self.root, "verify"), True),
            (os.path.join(self.root, "out", "cs"), False),
            (self.tick, False),
            (os.path.join(self.promotions, "tick-confs"), True),
        ]
        if os.path.isdir(self.promotions):
            with os.scandir(self.promotions) as it:
                for e in it:
                    if e.is_dir(follow_symlinks=False):
                        roots.append((os.path.join(e.path, "hellstone", "tick", "confs"), True))
        refs = set()
        for r, recursive in roots:
            self.scan_refs(r, recursive, refs)
        # The checkout cron runs from is one branch (main). Confs on the
        # integration branch and in lane worktrees name fixtures main does
        # not yet (2026-10-08: statelog's tape-e3 play-1024 confs), so the
        # reference set is the union over those too.
        for branch in self.args.ref_branch or []:
            n0 = len(refs)
            self.branch_refs(branch, refs)
            self.log(f"references: branch {branch} adds {len(refs) - n0}")
        lanes_dir = self.args.lanes_dir
        if lanes_dir and os.path.isdir(lanes_dir):
            n0 = len(refs)
            with os.scandir(lanes_dir) as it:
                for e in it:
                    if not e.is_dir(follow_symlinks=False):
                        continue
                    for sub in ("hellstone", "verify", "scripts"):
                        self.scan_refs(os.path.join(e.path, sub), True, refs)
            self.log(f"references: lane worktrees under {lanes_dir} add {len(refs) - n0}")
        # lane-local scenario confs name their own capture dirs
        for lane in self.lanes():
            lp = os.path.join(self.tick, lane)
            with os.scandir(lp) as it:
                for e in it:
                    if e.is_file() and e.name.endswith(".conf"):
                        try:
                            with open(e.path, "r", errors="ignore") as f:
                                for m in REF_RE.finditer(f.read()):
                                    refs.add(m.group(1).rstrip("/"))
                        except OSError:
                            pass
        self._refs = refs
        self.log(f"references: {len(refs)} paths from confs/tests/mk")
        return refs

    @staticmethod
    def scan_refs(r, recursive, refs):
        """Add the tick paths named by text files under r (out/ and .git skipped)."""
        if not os.path.isdir(r):
            return
        for dirpath, dirnames, filenames in os.walk(r):
            if not recursive:
                dirnames[:] = []
            dirnames[:] = [d for d in dirnames if d not in (".git", "bin", "obj", "out")]
            for fn in filenames:
                if os.path.splitext(fn)[1] not in TEXT_EXT:
                    continue
                p = os.path.join(dirpath, fn)
                try:
                    if os.path.getsize(p) > 4 << 20:
                        continue
                    with open(p, "r", errors="ignore") as f:
                        data = f.read()
                except OSError:
                    continue
                for m in REF_RE.finditer(data):
                    refs.add(m.group(1).rstrip("/"))

    def branch_refs(self, branch, refs):
        """Add the tick paths named in BRANCH's hellstone/, verify/, scripts/.
        A missing branch is fatal: a silently smaller reference set is what
        archived fixtures in use."""
        r = subprocess.run(["git", "-C", self.root, "grep", "-I", "-h", "-o", "-E",
                            r"out/cs/tick/[][A-Za-z0-9_.+@:~()/-]+", branch, "--",
                            "hellstone", "verify", "scripts"],
                           capture_output=True, text=True)
        if r.returncode not in (0, 1):
            sys.exit(f"tick-gc: git grep {branch} failed: {r.stderr.strip()}")
        for line in r.stdout.splitlines():
            for m in REF_RE.finditer(line):
                refs.add(m.group(1).rstrip("/"))

    def referenced(self, rel):
        """rel is tick-relative. True if a ref is inside it or names an ancestor."""
        rel = rel.rstrip("/")
        for r in self.refs():
            if r == rel or r.startswith(rel + "/") or rel.startswith(r + "/"):
                return True
        return False

    def archive(self, parent, names, out_path, size_hint):
        """tar names (relative to parent) into out_path, verify, remove names."""
        if os.path.exists(out_path):
            self.log(f"skip {out_path}: archive exists")
            return 0
        if not self.apply:
            self.planned += size_hint
            return size_hint
        tmp = out_path + ".tmp"
        tar = subprocess.Popen(["tar", "-C", parent, "-cf", "-"] + names, stdout=subprocess.PIPE)
        zst = subprocess.run(["zstd", "-T4", "-3", "-q", "-f", "-o", tmp], stdin=tar.stdout)
        tar.stdout.close()
        tar_rc = tar.wait()
        if tar_rc != 0 or zst.returncode != 0:
            self.log(f"FAIL archive {out_path} tar={tar_rc} zstd={zst.returncode}")
            try:
                os.remove(tmp)
            except OSError:
                pass
            return 0
        if subprocess.run(["zstd", "-t", "-q", tmp]).returncode != 0:
            self.log(f"FAIL verify {tmp}")
            return 0
        os.replace(tmp, out_path)
        for n in names:
            p = os.path.join(parent, n)
            if os.path.isdir(p) and not os.path.islink(p):
                shutil.rmtree(p)
            else:
                os.remove(p)
        self.freed += size_hint
        return size_hint

    # ---------- actions ----------
    def status(self):
        st = shutil.disk_usage(self.tick)
        print(f"disk {self.tick}: total {human(st.total)} used {human(st.used)} free {human(st.free)} ({100 * st.used / st.total:.0f}% used)")
        rows = []
        for lane in self.lanes():
            lp = os.path.join(self.tick, lane)
            ok, why = self.idle(lp, lane)
            rows.append((du(lp), lane, "idle" if ok else why))
        rows.sort(reverse=True)
        total = sum(r[0] for r in rows)
        print(f"lanes: {len(rows)}  total {human(total)}")
        for size, lane, state in rows[: self.args.top]:
            print(f"  {human(size):>8}  {lane}  [{state}]")
        n_arch = n_scn = n_sec = 0
        for lane in self.lanes():
            for fx in self.fixtures(lane):
                fp = os.path.join(self.tick, lane, fx)
                if os.path.isdir(os.path.join(fp, "scenario")):
                    n_scn += 1
                if os.path.isdir(os.path.join(fp, "sections")) and os.path.exists(os.path.join(fp, "manifest.json")):
                    n_sec += 1
            with os.scandir(os.path.join(self.tick, lane)) as it:
                n_arch += sum(1 for e in it if e.name.endswith(".tar.zst"))
        print(f"archives {n_arch}  scenario dirs {n_scn}  inline scenario captures {n_sec}")
        builds = 0
        if os.path.isdir(self.promotions):
            with os.scandir(self.promotions) as it:
                for e in it:
                    b = os.path.join(e.path, "out", "hellstone")
                    if os.path.isdir(b):
                        builds += du(b)
        print(f"promotion build dirs: {human(builds)}")

    def build_dirs(self):
        if not os.path.isdir(self.promotions):
            return
        with os.scandir(self.promotions) as it:
            trees = sorted(e.name for e in it if e.is_dir(follow_symlinks=False))
        for tree in trees:
            if self.target_reached():
                return
            tp = os.path.join(self.promotions, tree)
            b = os.path.join(tp, "out", "hellstone")
            if not os.path.isdir(b):
                continue
            if self.busy(tree):
                self.log(f"keep build {tree}: tmux session or gc-keep.txt")
                continue
            age = self.now - max(newest_mtime(tp, 1), newest_mtime(b, 1))
            if age < self.idle_s:
                self.log(f"keep build {tree}: written {age / 3600:.1f}h ago")
                continue
            size = du(b)
            self.log(f"rm build {tree}/out/hellstone {human(size)}")
            if self.apply:
                shutil.rmtree(b)
                self.freed += size
            else:
                self.planned += size

    def scenario(self):
        for lane in self.lanes():
            lp = os.path.join(self.tick, lane)
            ok, why = self.idle(lp, lane)
            if not ok:
                self.log(f"skip lane {lane}: {why}")
                continue
            for fx in self.fixtures(lane):
                if self.target_reached():
                    return
                fp = os.path.join(lp, fx)
                out = os.path.join(fp, "scenario.tar.zst")
                scn = os.path.join(fp, "scenario")
                if os.path.isdir(scn):
                    size = du(scn)
                    self.log(f"archive {lane}/{fx}/scenario {human(size)}")
                    self.archive(fp, ["scenario"], out, size)
                    continue
                sec = os.path.join(fp, "sections")
                man = os.path.join(fp, "manifest.json")
                has_step = any(os.path.isdir(os.path.join(fp, d)) for d in ("step", "before", "after"))
                if f"{lane}/{fx}" in self.refs():
                    # a conf names the fixture root itself: it may load the root capture
                    continue
                if os.path.isdir(sec) and os.path.exists(man) and has_step:
                    size = du(sec) + os.path.getsize(man)
                    self.log(f"archive {lane}/{fx}/{{sections,manifest.json}} {human(size)}")
                    self.archive(fp, ["sections", "manifest.json"], out, size)

    def unref(self):
        for lane in self.lanes():
            lp = os.path.join(self.tick, lane)
            ok, why = self.idle(lp, lane)
            if not ok:
                self.log(f"skip lane {lane}: {why}")
                continue
            if lane in self.refs():
                self.log(f"skip lane {lane}: a conf names the whole lane dir")
                continue
            for fx in self.fixtures(lane):
                if self.target_reached():
                    return
                rel = f"{lane}/{fx}"
                if self.referenced(rel):
                    continue
                fp = os.path.join(lp, fx)
                size = du(fp)
                if size < self.args.min_size:
                    continue
                self.log(f"archive unreferenced {rel} {human(size)}")
                self.archive(lp, [fx], os.path.join(lp, fx + ".tar.zst"), size)

    def dedupe(self):
        link_min = self.args.link_min
        state = self.load_state()
        done = state.setdefault("dedupe", {})
        for lane in self.lanes():
            lp = os.path.join(self.tick, lane)
            ok, why = self.idle(lp, lane)
            if not ok:
                self.log(f"skip lane {lane}: {why}")
                continue
            if not self.args.rescan and done.get(lane, 0) >= newest_mtime(lp):
                continue
            by_size = {}
            for dirpath, dirnames, filenames in os.walk(lp):
                dirnames[:] = [d for d in dirnames if d not in PROTECTED_IN_LANE]
                for fn in filenames:
                    if fn.endswith((".tar.zst", ".tape", ".tmp")):
                        continue
                    p = os.path.join(dirpath, fn)
                    try:
                        st = os.lstat(p)
                    except OSError:
                        continue
                    if not os.path.isfile(p) or os.path.islink(p) or st.st_size < link_min:
                        continue
                    by_size.setdefault(st.st_size, []).append((p, st.st_ino, st.st_dev))
            lane_freed = 0
            for size, entries in by_size.items():
                inodes = {}
                for p, ino, dev in entries:
                    inodes.setdefault((dev, ino), []).append(p)
                if len(inodes) < 2:
                    continue
                groups = {}
                for (dev, ino), paths in inodes.items():
                    rep = sorted(paths)[0]
                    try:
                        h = hashlib.sha256()
                        with open(rep, "rb") as f:
                            for chunk in iter(lambda: f.read(1 << 20), b""):
                                h.update(chunk)
                    except OSError:
                        continue
                    groups.setdefault((dev, h.hexdigest()), []).append(rep)
                for (dev, _), reps in groups.items():
                    if len(reps) < 2:
                        continue
                    reps.sort()
                    src = reps[0]
                    for dst in reps[1:]:
                        if not filecmp.cmp(src, dst, shallow=False):
                            continue
                        if self.apply:
                            tmp = dst + ".gc-link"
                            try:
                                os.link(src, tmp)
                                os.replace(tmp, dst)
                            except OSError as e:
                                self.log(f"FAIL link {dst}: {e}")
                                try:
                                    os.remove(tmp)
                                except OSError:
                                    pass
                                continue
                            self.freed += size
                        else:
                            self.planned += size
                        lane_freed += size
                if self.target_reached():
                    break
            if lane_freed:
                self.log(f"dedupe {lane}: {human(lane_freed)} across identical files >= {human(link_min)}")
            if self.target_reached():
                if self.apply:
                    self.save_state(state)
                return
            if self.apply:
                done[lane] = time.time()
                self.save_state(state)

    # ---------- promotion trees ----------
    def git(self, *args, cwd=None, input=None):
        return subprocess.run(["git"] + list(args), cwd=cwd, input=input,
                              capture_output=True, text=True)

    def canonical_index(self):
        """Commit set and patch-id set of canonical main (read-only)."""
        if getattr(self, "_canon", None) is not None:
            return self._canon
        commits = set(self.git("-C", self.root, "rev-list", "main").stdout.split())
        log = subprocess.run(["git", "-C", self.root, "log", "-p", "--no-merges", "--format=commit %H", "main"],
                             capture_output=True)
        pid = subprocess.run(["git", "patch-id", "--stable"], input=log.stdout, capture_output=True)
        pids = {l.split()[0] for l in pid.stdout.decode().splitlines() if l.strip()}
        # cherry-picks keep the subject even when an integrator resolved a
        # conflict (new diff) or re-committed the lane (new author date)
        keys = set(self.git("-C", self.root, "log", "--no-merges", "--format=%s", "main").stdout.splitlines())
        self._canon = (commits, pids, keys)
        return self._canon

    def tree_unpromoted(self, tp):
        """Commits reachable from the tree's HEAD or branches with no patch-equivalent in canonical main."""
        commits, pids, keys = self.canonical_index()
        r = self.git("-C", tp, "rev-list", "--no-merges", "HEAD", "--branches")
        if r.returncode != 0:
            return None
        extra = [c for c in r.stdout.split() if c not in commits]
        if not extra:
            return []
        meta = self.git("-C", tp, "log", "--no-walk", "--format=%H %s", *extra).stdout.splitlines()
        extra = [m.split(" ", 1)[0] for m in meta if m.split(" ", 1)[1] not in keys]
        if not extra:
            return []
        log = subprocess.run(["git", "-C", tp, "log", "-p", "--no-walk", "--format=commit %H"] + extra,
                             capture_output=True)
        pid = subprocess.run(["git", "patch-id", "--stable"], input=log.stdout, capture_output=True)
        out = []
        for l in pid.stdout.decode().splitlines():
            parts = l.split()
            if len(parts) == 2 and parts[0] not in pids:
                out.append(parts[1])
        # commits with an empty diff produce no patch-id; count them as promoted
        return out

    def tree_age(self, tp):
        """Seconds since the worktree changed; .git is ignored because git status rewrites the index."""
        newest = 0
        try:
            with os.scandir(tp) as it:
                for e in it:
                    if e.name == ".git":
                        continue
                    newest = max(newest, newest_mtime(e.path, 1))
        except OSError:
            return 0
        return self.now - newest

    def trees_list(self):
        if not os.path.isdir(self.promotions):
            return []
        with os.scandir(self.promotions) as it:
            return sorted(e.name for e in it
                          if e.is_dir(follow_symlinks=False) and os.path.isdir(os.path.join(e.path, ".git")))

    def trees(self):
        rows = []
        for name in self.trees_list():
            tp = os.path.join(self.promotions, name)
            dirty = len(self.git("-C", tp, "status", "--porcelain", "--untracked-files=no").stdout.splitlines())
            un = self.tree_unpromoted(tp)
            age = self.tree_age(tp) / 86400
            rows.append((du(tp), name, dirty, "?" if un is None else len(un), age,
                         os.path.isdir(os.path.join(tp, "out", "hellstone"))))
        rows.sort(reverse=True)
        print(f"{'size':>8}  {'name':40} dirty unpromoted  age(d) build")
        for size, name, dirty, un, age, build in rows[: self.args.top]:
            print(f"{human(size):>8}  {name:40} {dirty:>5} {un:>10}  {age:6.1f} {'y' if build else ''}")
        print(f"total {human(sum(r[0] for r in rows))} in {len(rows)} trees")

    def retire(self):
        """Archive promotion trees into archive/trees.git + archive/<tree>.extras.tar.zst, then remove them.

        With --tree NAME: retire exactly those trees (dirty or unpromoted work is kept in
        the archive: tracked edits as .gc-dirty.patch inside the extras tar).
        Without --tree: retire every tree that is idle for --tree-idle-days, has no tmux
        session or gc-keep line, no tracked edits, and no commit missing from canonical main.
        Restore: git clone -q <root> T && git -C T fetch -q archive/trees.git refs/trees/<tree>/HEAD
        && git -C T checkout -q --detach FETCH_HEAD && zstd -dc archive/<tree>.extras.tar.zst | tar -C T -x
        """
        arch = os.path.join(self.promotions, "archive")
        repo = os.path.join(arch, "trees.git")
        explicit = self.args.tree or []
        names = explicit or self.trees_list()
        for name in names:
            if self.target_reached() and not explicit:
                return
            tp = os.path.join(self.promotions, name)
            if not os.path.isdir(os.path.join(tp, ".git")):
                self.log(f"skip tree {name}: not a git tree")
                continue
            if self.busy(name):
                self.log(f"skip tree {name}: tmux session or gc-keep.txt")
                continue
            dirty = self.git("-C", tp, "status", "--porcelain", "--untracked-files=no").stdout.strip()
            un = self.tree_unpromoted(tp)
            if un is None:
                self.log(f"skip tree {name}: git rev-list failed")
                continue
            if not explicit:
                age = self.tree_age(tp)
                if age < self.args.tree_idle_days * 86400 or dirty or un:
                    continue
            size = du(tp)
            head = self.git("-C", tp, "rev-parse", "HEAD").stdout.strip()
            self.log(f"retire tree {name} {human(size)} head={head[:9]} unpromoted={len(un)} dirty={'y' if dirty else 'n'}")
            if not self.apply:
                self.planned += size
                continue
            os.makedirs(arch, exist_ok=True)
            if not os.path.isdir(repo):
                self.git("init", "-q", "--bare", repo)
            f = self.git("-C", repo, "fetch", "-q", "--no-tags", tp,
                         f"+HEAD:refs/trees/{name}/HEAD", f"+refs/heads/*:refs/trees/{name}/heads/*")
            got = self.git("-C", repo, "rev-parse", f"refs/trees/{name}/HEAD").stdout.strip()
            if f.returncode != 0 or got != head:
                self.log(f"FAIL retire {name}: fetch rc={f.returncode} {f.stderr.strip()[:200]}")
                continue
            if dirty:
                d = subprocess.run(["git", "-C", tp, "diff", "--binary", "HEAD"], capture_output=True)
                with open(os.path.join(tp, ".gc-dirty.patch"), "wb") as fh:
                    fh.write(d.stdout)
            others = self.git("-C", tp, "ls-files", "-o", "--directory", "-z").stdout.split("\0")
            others = [o.rstrip("/") for o in others if o]
            if others:
                lst = os.path.join(arch, name + ".extras.lst")
                with open(lst, "w") as fh:
                    fh.write("\n".join(others) + "\n")
                out = os.path.join(arch, name + ".extras.tar.zst")
                tar = subprocess.Popen(["tar", "-C", tp, "--exclude=out/hellstone", "--exclude=.build",
                                        "-cf", "-", "-T", lst], stdout=subprocess.PIPE)
                zst = subprocess.run(["zstd", "-T8", "-3", "-q", "-f", "-o", out], stdin=tar.stdout)
                tar.stdout.close()
                trc = tar.wait()
                os.remove(lst)
                if trc != 0 or zst.returncode != 0 or subprocess.run(["zstd", "-t", "-q", out]).returncode != 0:
                    self.log(f"FAIL retire {name}: extras tar={trc} zstd={zst.returncode}")
                    continue
            with open(os.path.join(arch, "trees.tsv"), "a") as fh:
                fh.write(f"{time.strftime('%Y-%m-%d')}\t{name}\t{head}\tunpromoted={len(un)}\t"
                         f"dirty={'y' if dirty else 'n'}\textras={'y' if others else 'n'}\n")
            shutil.rmtree(tp)
            self.freed += size

    def restore(self):
        for a in self.args.archive or []:
            a = os.path.abspath(a)
            parent = os.path.dirname(a)
            self.log(f"restore {a} into {parent}")
            if not self.apply:
                continue
            zst = subprocess.Popen(["zstd", "-dc", a], stdout=subprocess.PIPE)
            tar = subprocess.run(["tar", "-C", parent, "-x"], stdin=zst.stdout)
            zst.stdout.close()
            if zst.wait() != 0 or tar.returncode != 0:
                self.log(f"FAIL restore {a}")
                continue
            os.remove(a)

    def auto(self):
        free = self.free_bytes()
        if self.args.low_water and free >= self.args.low_water:
            print(f"free {human(free)} >= low water {human(self.args.low_water)}: nothing to do")
            return
        for step in (self.build_dirs, self.scenario, self.unref, self.dedupe, self.retire):
            if self.target_reached():
                break
            step()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("actions", nargs="+",
                    choices=["status", "build-dirs", "scenario", "unref", "dedupe", "trees", "retire", "restore", "auto"])
    ap.add_argument("--root", default=DEFAULT_ROOT, help="repo root (default: parent of scripts/)")
    ap.add_argument("--apply", action="store_true", help="actually archive/delete (default: dry run)")
    ap.add_argument("--idle-hours", type=float, default=6.0, help="a lane or tree written more recently is skipped")
    ap.add_argument("--min-size", type=parse_size, default="50M", help="unref: smallest fixture dir worth archiving")
    ap.add_argument("--link-min", type=parse_size, default="1M", help="dedupe: smallest file to hardlink")
    ap.add_argument("--target-free", type=parse_size, default=None, help="stop once the disk has this much free")
    ap.add_argument("--low-water", type=parse_size, default="40G",
                    help="auto: do nothing while free >= this (free = the smaller of out/cs/tick and the repo disk)")
    ap.add_argument("--rescan", action="store_true", help="dedupe: rehash lanes already deduped (gc-state.json)")
    ap.add_argument("--lane", action="append", help="restrict to this lane (repeatable)")
    ap.add_argument("--keep", action="append", help="never touch this tree or lane (repeatable; also out/cs/tick/gc-keep.txt, one name per line)")
    ap.add_argument("--tree", action="append", help="retire: this promotion tree, even if dirty or unpromoted (repeatable)")
    ap.add_argument("--tree-idle-days", type=float, default=3.0, help="retire/auto: idle days before a promoted tree goes")
    ap.add_argument("--archive", action="append", help="restore: archive path (repeatable)")
    ap.add_argument("--ref-branch", action="append", default=None,
                    help="also count fixtures named on this git branch (repeatable; default main and statelog)")
    ap.add_argument("--lanes-dir", default=os.path.join(os.path.dirname(DEFAULT_ROOT), "luminite-lanes"),
                    help="also count fixtures named in every worktree here (hellstone/, verify/, scripts/); '' to skip")
    ap.add_argument("--top", type=int, default=25, help="rows to print in status/trees")
    args = ap.parse_args()
    if args.ref_branch is None:
        args.ref_branch = ["main", "statelog"]
    if "auto" in args.actions and args.target_free is None:
        args.target_free = parse_size("70G")
    gc = GC(args)
    if not os.path.isdir(gc.tick):
        print(f"no fixture cache at {gc.tick}", file=sys.stderr)
        return 2
    if gc.apply:
        lock = open(os.path.join(gc.tick, ".gc.lock"), "w")
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError:
            print("another tick-gc.py --apply run holds out/cs/tick/.gc.lock; exiting")
            return 0
    before = gc.free_bytes()
    for action in args.actions:
        getattr(gc, action.replace("-", "_"))()
    after = gc.free_bytes()
    if gc.apply:
        print(f"freed {human(gc.freed)} (disk free {human(before)} -> {human(after)})")
    else:
        print(f"would free about {human(gc.planned)} (disk free {human(before)}); rerun with --apply")
    return 0


if __name__ == "__main__":
    sys.exit(main())
