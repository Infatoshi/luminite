"""gen_full.py: the whole hellstone tick as host+device CUDA units.

Every hellstone source file the tick reaches becomes one CUDA unit
(gen/hs/src/<dir>/<file>.cu, compiled with -rdc) and every header a copy
(gen/hs/include, gen/hs/src), with mechanical edits only:
  - every function declaration and definition gets TG_HD
    (__host__ __device__), except variadic ones, which stay host only
    (device calls to tr_tick_sim_fail and the *_unimp helpers are macros in
    tg_full_post.h);
  - every file-scope const table gets a __device__ twin (name_d) and
    function bodies read it through TG_T(name);
  - a function that reads or writes a mutable global, the checkpoint tree
    (tr_ck_*, ck-> other than ck->world) or calls host-only libc keeps its
    body for the host and gets a cold device body: it records the function
    as the env's cold site (the env goes to the CPU) and returns 0;
  - C99 designated array initializers become positional (C++ has none).
The host side of every unit is the hellstone text, so CPU results do not
change; the device side runs the same text wherever it is not cold.

Writes gen/ next to this file: the units, units.txt and cold_sites.txt (the
cold site number of each cold function). Output files are rewritten only
when their text changes, so make rebuilds only what changed.
Usage: python3 gen_full.py HELLSTONE_DIR [OUT_DIR]
"""
import os
import re
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "arena"))
HS = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "..", "hellstone"))
OUT = os.path.abspath(sys.argv[2] if len(sys.argv) > 2 else os.path.join(HERE, "gen"))
sys.argv = [sys.argv[0], HS]
import gen_device as gd  # noqa: E402  (top_items, strip_comments, undesignate, expand_includes)

ROOTS = ["tr_tick_run_in_world", "tr_tick_apply_action", "tr_client_frame_before_tick",
         "tr_client_frame_after_action", "tr_tick_action_idle",
         # full_gpu's k_seed: the per-process state tr_tick_sim_load resets
         "tr_item_ammo_prop_fresh_reset"]
SKIP_DIRS = ("fuzz",)

IDENT = re.compile(r"[A-Za-z_]\w*")
CALL = re.compile(r"\b([A-Za-z_]\w*)\s*\(")
# The device gets each env's whole checkpoint (tree arena relocated, see
# full_gpu.cu), so tree code runs there as it is. Off: tree code is cold.
RELOCATED_TREE = True

# Checkpoint members the device checkpoint carries (world tiles, the
# world_owned flag); any other member, or the tree API, is host only.
CK_TREE = re.compile(r"\btr_ck_\w+|\bck_obj_field\w*|\bck_find_field\w*"
                     r"|(?:->|\b)ck\s*->\s*(?!(?:world|world_owned)\b)\w+")
HOST_ONLY = {"realloc", "qsort", "bsearch", "fopen", "fclose",
             "fread", "fwrite", "fseek", "ftell", "fflush", "fputs", "fputc", "exit",
             "time", "clock", "clock_gettime", "strtoul", "strtod", "sscanf",
             "strcat", "strdup",
             "vsnprintf", "va_start", "mmap", "munmap", "open", "close", "read", "write",
             "pthread_mutex_lock", "pthread_once", "__atomic_load_n", "__atomic_store_n",
             "__sync_fetch_and_add", "atomic_fetch_add", "atomic_load", "atomic_store", "qsort_r", "memfd_create", "sysconf"}
KEYWORDS = {"if", "for", "while", "switch", "return", "sizeof", "do", "else", "case",
            "defined", "__attribute__", "typeof", "_Static_assert", "static_assert"}


def write_if_changed(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    try:
        if open(path).read() == text:
            return
    except OSError:
        pass
    open(path, "w").write(text)


def rel(p):
    return os.path.relpath(p, HS)


def fn_head(text):
    return text[:text.find("{")]


def is_variadic(head):
    return re.search(r"\.\.\.\s*\)", head) is not None


FN_DECL = re.compile(r"^(?!typedef\b)(?!.*\(\s*\*)[^=;{}]*?\b([A-Za-z_]\w*)\s*\(([^;{}]*)\)\s*"
                     r"(?:__attribute__\s*\(\(.*?\)\)\s*)*;$", re.S)
VAR_NAME = re.compile(r"([A-Za-z_]\w*)\s*(\[[^\]]*\])*\s*(=|;)")


def collapse(t):
    """Replace every balanced {...} with {} (struct bodies, initializers)."""
    out, depth = [], 0
    for ch in t:
        if ch == "{":
            if depth == 0:
                out.append("{")
            depth += 1
        elif ch == "}":
            depth -= 1
            if depth == 0:
                out.append("}")
        elif depth == 0:
            out.append(ch)
    return "".join(out)


def classify_var(text):
    """(names, is_const, is_static, is_extern) of a file-scope variable item, or None."""
    t = text.strip()
    if t.startswith("typedef") or t.startswith("#"):
        return None
    tc = collapse(t)
    if re.fullmatch(r"(struct|union|enum)\b[^;]*\{\}\s*;?", tc):
        return None
    head = tc.split("=")[0].rstrip().rstrip(";")
    fp = re.search(r"\(\s*\*\s*(const\s+)?([A-Za-z_]\w*)\s*(\[[^\]]*\])*\s*\)\s*\(", head)
    if fp and "(" not in head[:fp.start()]:
        # a function pointer variable: void (*name)(void)
        return ([fp.group(2)], bool(fp.group(1)), bool(re.match(r"\s*static\b", t)),
                bool(re.match(r"\s*extern\b", t)))
    k = head.find("(")
    if k >= 0 and re.search(r"[A-Za-z_0-9]\s*$", head[:k]):
        return None  # a function declaration (or an attribute)
    parts = [x for x in head.split(",") if x.strip()]
    names = []
    for x in parts:
        m = re.search(r"([A-Za-z_]\w*)\s*(\[[^\]]*\])*\s*$", x)
        if not m:
            return None
        names.append(m.group(1))
    if not names or names[0] in ("struct", "union", "enum", "const", "static", "extern"):
        return None
    m = re.search(r"([A-Za-z_]\w*)\s*(\[[^\]]*\])*\s*$", parts[0])
    prefix = parts[0][:m.start(1)]
    star = prefix.rfind("*")
    is_array = "[" in parts[0][m.start(1):]
    is_const = ("const" in prefix[star + 1:]) or (is_array and "=" in tc and "const" in prefix)
    return (names, is_const, bool(re.match(r"\s*static\b", t)), bool(re.match(r"\s*extern\b", t)))


def merge_tails(its):
    """Join `struct {...}` items with the declarators after them."""
    out = []
    for it in its:
        kind, name, text = it
        if (out and kind in ("decl", "data") and out[-1][0] == "data"
                and out[-1][2].rstrip().endswith("}")
                and re.search(r"\b(struct|union|enum)\b", out[-1][2][:out[-1][2].find("{")])
                and not re.match(r"\s*(static|extern|typedef|const|struct|union|enum|#)\b", text)
                and not re.match(r"\s*\w+\s+[\w\*]", text)):
            out[-1] = ("data", name, out[-1][2] + " " + text.strip())
        else:
            out.append(it)
    return out


CXX_KW = {"template", "new", "delete", "class", "this", "private", "public", "protected",
          "operator", "namespace", "typename", "virtual", "friend", "try", "catch", "throw",
          "explicit", "export", "mutable", "using", "typeid", "and", "or", "not", "xor",
          "bitand", "bitor", "compl", "and_eq", "or_eq", "not_eq", "xor_eq", "nullptr"}
CXX_KW_RE = re.compile(r"\b(%s)\b" % "|".join(sorted(CXX_KW)))
STRING_RE = re.compile(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'')


def cxx_names(text):
    """Rename C identifiers that are C++ keywords (name_), outside literals."""
    out, pos = [], 0
    for m in STRING_RE.finditer(text):
        out.append(CXX_KW_RE.sub(r"\1_", text[pos:m.start()]))
        out.append(m.group(0))
        pos = m.end()
    out.append(CXX_KW_RE.sub(r"\1_", text[pos:]))
    return "".join(out)


INC_DIRS = [os.path.join(HS, "..", "out", "hellstone", "gen")]


def expand_includes(path, seen=None):
    """Inline `#include "x.inc"` (generated tables) from the file's directory
    or out/hellstone/gen, so their tables get device twins."""
    seen = seen or set()
    out = []
    for line in open(path, errors="replace").read().splitlines():
        m = re.match(r'\s*#include\s+"([^"]+\.inc)"', line)
        if m:
            for d in [os.path.dirname(path)] + INC_DIRS:
                q = os.path.join(d, m.group(1))
                if os.path.exists(q) and q not in seen:
                    seen.add(q)
                    out.append(expand_includes(q, seen))
                    break
            else:
                out.append(line)
            continue
        out.append(line)
    return "\n".join(out)


def parse(path, expand=False):
    raw = expand_includes(path) if expand else open(path, errors="replace").read()
    its = merge_tails(gd.top_items(gd.strip_comments(raw)))
    return [(k, n, t if k == "pp" else cxx_names(t)) for k, n, t in its]


# ---- pass 1: index every source and header -------------------------------
srcs = []
hdrs = []
for root in (os.path.join(HS, "src"), os.path.join(HS, "include")):
    for dp, dns, fs in os.walk(root):
        dns[:] = sorted(d for d in dns if d not in SKIP_DIRS)
        for f in sorted(fs):
            p = os.path.join(dp, f)
            if f.endswith(".c") and "/src/" in p:
                srcs.append(p)
            elif f.endswith(".h"):
                hdrs.append(p)

items = {p: parse(p, expand=True) for p in srcs}
hitems = {p: parse(p) for p in hdrs}

defs = {}        # function name -> (path, text)  (first definition)
tables_ext = {}  # extern const table name -> header path
mutable = set()  # mutable global names (file-scope, any file)
file_tables = {}
for p, its in list(items.items()) + list(hitems.items()):
    ft = set()
    for kind, name, text in its:
        if kind == "fn" and name:
            defs.setdefault(name, (p, text))
        elif kind in ("data", "decl"):
            if kind == "decl" and FN_DECL.match(text.strip()):
                continue
            v = classify_var(text)
            if not v:
                continue
            vnames, is_const, is_static, is_extern = v
            for vname in vnames:
                if is_const:
                    ft.add(vname)
                    if is_extern or (not is_static and p.endswith(".c")):
                        tables_ext.setdefault(vname, p)
                else:
                    mutable.add(vname)
    file_tables[p] = ft

WEAK_RE = re.compile(r"__attribute__\s*\(\(\s*weak\s*\)\)")
STRONG = set()
for p, its in items.items():
    for kind, name, text in its:
        if kind == "fn" and name and not WEAK_RE.search(fn_head(text)):
            STRONG.add(name)
VARIADIC = {n for n, (p, t) in defs.items() if is_variadic(fn_head(t))}
for p, its in hitems.items():
    for kind, name, text in its:
        if kind == "fn" and name and is_variadic(fn_head(text)):
            VARIADIC.add(name)

# Reachable functions and the files that define them.
seen = set()
todo = list(ROOTS)
while todo:
    n = todo.pop()
    if n in seen or n not in defs:
        continue
    seen.add(n)
    for c in CALL.findall(defs[n][1]):
        if c not in seen and c not in KEYWORDS:
            todo.append(c)
    # function names taken by address (phase tables) are reachable too
    for c in IDENT.findall(defs[n][1]):
        if c in defs and c not in seen:
            todo.append(c)
# Functions named in the reached files' tables (phase tables) are reachable
# too; repeat until no file is added.
while True:
    unit_files = sorted({defs[n][0] for n in seen if defs[n][0].endswith(".c")})
    more = []
    for p in unit_files:
        for kind, name, text in items[p]:
            if kind == "data":
                more += [c for c in IDENT.findall(text) if c in defs and c not in seen]
    if not more:
        break
    todo = more
    while todo:
        n = todo.pop()
        if n in seen or n not in defs:
            continue
        seen.add(n)
        for c in IDENT.findall(defs[n][1]):
            if c in defs and c not in seen:
                todo.append(c)
# Files defining the extern tables the reached code reads.
used_ids = set()
for n in seen:
    used_ids.update(IDENT.findall(defs[n][1]))
for t, p in tables_ext.items():
    if t in used_ids and p.endswith(".c") and p not in unit_files:
        unit_files.append(p)
unit_files.sort()


# ---- pass 2: emit ----------------------------------------------------------
cold_sites = []


# Device bodies for functions whose host body touches host-only state but
# has no effect on the sim in the env's configuration. Each is exact for
# the condition in its comment; the host keeps the hellstone body.
OVERRIDES = {
    # rng_stream.c: with s->verify off (the env clears it) and no detail log
    # (TICK_RNG_DETAIL unset) a draw records nothing.
    "record_call": "(void)s; (void)site; (void)op; (void)arg0; (void)arg1; (void)result_i32; "
                   "(void)result_bits; (void)draws; return;",
    # tick_worldgen.c: chunk dirty marks are the CPU's store and scene-cache
    # bookkeeping (in the checkpoint), not tick state; the GPU skips them.
    "tr_tick_dirty_bind": "(void)sim; return;",
    "tr_tick_dirty_unbind": "return;",
    "tr_tick_dirty_xy": "(void)x; (void)y; return;",
    # tick_sim.c: the per-sim side pools, from the device heap (calloc on
    # the host). The same lookup and size check.
    "tr_tick_sim_pool": "if (!sim || id < 0 || id >= TR_TICK_SIM_POOL_IDS || size == 0) return NULL; "
                        "if (sim->pool_ptr[id]) return sim->pool_size[id] == size ? sim->pool_ptr[id] : NULL; "
                        "sim->pool_ptr[id] = malloc(size); "
                        "if (!sim->pool_ptr[id]) { tg_cold(1u); return NULL; } "
                        "memset(sim->pool_ptr[id], 0, size); sim->pool_size[id] = size; return sim->pool_ptr[id];",
}

# World generation passes reached from the tick (meteors, orbs, chests,
# dungeons) run on the CPU for now: whole files of cold stubs, which also
# compile in seconds (buried_chest.c alone took over 15 minutes at -O0).
COLD_WORLDGEN = ("/pass_", "buried_chest", "dungeon_furniture", "hive_biome", "cave_house",
                 "desert_entrances", "granite_biome", "chasm_runner", "dunes_pass", "minecart_track")


# pass_015_support.c is the tick's tile-break support (KillTile checks,
# signs), not a generation pass.
HOT_WORLDGEN = ("pass_015_support",)


def cold_file(path):
    r = rel(path)
    return (r.startswith("src/worldgen/") and any(c in r for c in COLD_WORLDGEN)
            and not any(h in r for h in HOT_WORLDGEN))


# Globals that hold per-tick scratch (cleared before use every tick): on
# the device each env gets its own copy (name_dv[env]); the host keeps the
# global. The name must be reset within the tick before it is read.
ENV_GLOBALS = {
    "s_players", "s_npcs", "s_sleepers",  # sitting.c anchors, cleared in DoUpdate
    # checkpoint.c's name-lookup caches (checked by name pointer before use):
    # per world, since tree and section addresses differ between worlds; the
    # GPU build sizes the field cache with TR_CK_FIELD_CACHE
    "g_ck_field_cache", "g_ck_sec_cache",
    # hurt.c: the Hurt call's context, set by the caller and reset to these
    # initial values after every Hurt
    "s_hurt_incoming_mul", "s_hurt_source_mul", "s_hurt_pvp", "s_hurt_death_player",
    "s_hurt_npc", "s_hurt_proj_type",
    # collision_query.c: the query of the current call, set on entry
    "s_cq",
    # tick_worldgen.c: the worldgen view of one attach / detach bracket
    "s_wg", "s_tick", "s_attached",
    # collision_tile.c: Main.tileSolid / tileSolidTop copied at sim load
    # (full_gpu's k_seed makes the same tr_collision_set_live_tables call)
    "s_live_solid", "s_live_solid_top", "s_live_set",
    # per-call statics that sim load resets to 0 (tr_world_reset_process_state)
    "s_logic_trip_n", "s_logic_trip_x", "s_logic_trip_y", "s_logic_trip_pa", "g_merge_up", "g_merge_down", "g_merge_left", "g_merge_right",
    "g_tile_reframe_count", "g_no_liquid_check", "g_kill_dust_done", "g_fossil_break",
    "s_tile_reframe_count",
    # per-call flags and cursors, set or reset by their caller every call
    "s_trail_pos_only", "s_ht_pool", "s_release_slot", "s_flag13", "s_dust_cur", "s_damage_num",
    "s_ai075_ds", "ai16_returned", "s_walk_flag2", "s_186_ds",
    # a file-scope name-lookup hint (checked before use)
    "s_conveyor_hint",
    # minecart.c tables, filled on first use (mc_ready) the same in every env
    "mc_left", "mc_right", "mc_tile_height", "mc_track_type", "mc_boost_left", "mc_ready",
    # item_new.c: item types SetDefaults'd during the run, reset by sim load
    # (full_gpu's k_seed makes the same reset)
    "s_ammo_prop_fresh",
    # tick_sim.c: the store's debug poison cursor (row and slot being
    # stored; read only by the host-side poison check)
    "s_cur_row", "s_cur_slot", "s_poison_check", "s_poison_found", "s_poison",
    "s_poison_skip_items",
}
ENV_INITS = []  # unit ids with initialized scratch globals (tg_envinit_<id>)
ENV_UNITS = []  # unit ids with scratch globals (tg_envsize_<id>, tg_envbind_<id>)

# Device versions of libc calls, injected only into units that call them.
DEVICE_SHIMS = {
    "strtol": ("__device__ long tg_d_strtol(const char *s, char **end, int base);", "tg_d_strtol"),
    "atoi": ("__device__ int tg_d_atoi(const char *s);", "tg_d_atoi"),
    "memmove": ("__device__ void *tg_d_memmove(void *d, const void *s, size_t n);", "tg_d_memmove"),
    "strchr": ("__device__ char *tg_d_strchr(const char *s, int c);", "tg_d_strchr"),
    "strrchr": ("__device__ char *tg_d_strrchr(const char *s, int c);", "tg_d_strrchr"),
    "strncpy": ("__device__ char *tg_d_strncpy(char *d, const char *s, size_t n);", "tg_d_strncpy"),
    "strcpy": ("__device__ char *tg_d_strcpy(char *d, const char *s);", "tg_d_strcpy"),
    # a NULL from the device heap ends the env (cold site 3): the CPU's
    # malloc does not fail, so a NULL path would diverge silently
    "malloc": ("__device__ void *tg_d_malloc(size_t sz);", "tg_d_malloc"),
    "calloc": ("__device__ void *tg_d_calloc(size_t n, size_t sz);", "tg_d_calloc"),
    "strstr": ("__device__ char *tg_d_strstr(const char *h, const char *n);", "tg_d_strstr"),
    # a fatal stop on the CPU: the env ends (cold site 2) on the device
    "abort": ("__device__ void tg_d_abort(void);", "tg_d_abort"),
}

REDIRECTED = {"tr_tick_sim_fail", "wu_unimp", "wu_unimp_liq", "pp_unimp_col", "wr_unimp"}


# Whole tile array calls (copy, clear, compare a world): the device world's
# columns are tg_tiles.h proxies, not arrays, so these functions are cold.
TILE_ARRAY_CALL = re.compile(r"\b(?:memcpy|memset|memcmp|memmove|free)\s*\([^;]*?(?:->|\.)"
                             r"(?:tile_type|wall_type|liquid|visibility|state)\s*[,)]")


def cold_reason(name, text):
    body = text[text.find("{"):]
    if TILE_ARRAY_CALL.search(body):
        return "whole tile array"
    ids = set(IDENT.findall(body))
    var = sorted((set(CALL.findall(body)) & VARIADIC) - REDIRECTED)
    if var:
        return "variadic call " + var[0]
    mut = sorted((ids & mutable) - ENV_GLOBALS)
    if mut:
        return "global " + mut[0]
    if not RELOCATED_TREE and CK_TREE.search(body):
        return "checkpoint tree"
    host = sorted(set(CALL.findall(body)) & HOST_ONLY)
    if host:
        return "host call " + host[0]
    for m in re.finditer(r"\bstatic\s+(?!const\b)([^;(]*);", body):
        names = [re.sub(r"\[.*", "", x.split("=")[0]).strip(" *\t\n") for x in m.group(1).split(",")]
        names = [n.split()[-1] if n.split() else n for n in names]
        if any("hint" not in n and n not in LOCAL_SCRATCH for n in names):
            return "local static"
    return None


def tg_g(text):
    pat = re.compile(r"(?<![\w.>])(%s)\b" % "|".join(sorted(ENV_GLOBALS)))
    return pat.sub(lambda m: "TG_G(%s)" % m.group(1), text)


def tg_t(text, tables):
    text = tg_g(text)
    if not tables:
        return text
    pat = re.compile(r"(?<![\w.>])(%s)\b" % "|".join(sorted(map(re.escape, tables), key=len,
                                                            reverse=True)))
    return pat.sub(lambda m: "TG_T(%s)" % m.group(1), text)


# Function-local statics that are per-call scratch (filled before they are
# read in the same call): plain locals on the device, like the hints.
LOCAL_SCRATCH = {"gh_list"}
HINT_STATIC = re.compile(r"\bstatic(\s+(?!const\b)[\w\s\*]*?\b(?:\w*hint\w*|%s)\b[^;(]*;)"
                         % "|".join(sorted(LOCAL_SCRATCH)))


def drop_local_static_const(body):
    # Function-local name-lookup hints (checked by name before use) are
    # plain locals on the device: every call scans, with the same result.
    body = HINT_STATIC.sub(r"TG_HINT_STATIC\1", body)
    return re.sub(r"\bstatic\s+(const\b)", r"\1", body)


VOIDP_CALLS = ("tr_tick_sim_pool", "malloc", "calloc", "realloc")


def wrap_voidp(body):
    """`= f(...)` / `return f(...)` for a void * returning f: tg_vp(f(...))."""
    for fn in VOIDP_CALLS:
        pat = re.compile(r"((?<![=!<>])=(?!=)|\breturn)(\s*)(%s\s*\()" % fn)
        pos = 0
        out = []
        while True:
            m = pat.search(body, pos)
            if not m:
                break
            k = m.end()
            depth = 1
            while depth:
                depth += {"(": 1, ")": -1}.get(body[k], 0)
                k += 1
            out.append(body[pos:m.start()] + m.group(1) + m.group(2) + "tg_vp(" + body[m.start(3):k] + ")")
            pos = k
        out.append(body[pos:])
        body = "".join(out)
    return body


COL_F = {"tile_type": 0, "wall_type": 1, "liquid": 2, "visibility": 3, "state": 4}
COL_T = {"tile_type": "uint16_t", "wall_type": "uint16_t", "liquid": "tr_liquid_t",
         "visibility": "uint8_t", "state": "tr_tile_state_t"}
COL_COPY = re.compile(r"\b(\w+)\s*=\s*(?:\w+\s*->\s*world\s*\.|\bw\s*->|\bworld\s*->|\bworld\s*\.)\s*"
                      r"(tile_type|wall_type|liquid|visibility|state)\s*;")


def col_locals(body):
    """A local that holds a world tile column (t = w->tile_type) gets the
    column type in device code (TG_COLV), so its indexing sees the env's
    changed tiles."""
    for m in COL_COPY.finditer(body):
        var, col = m.group(1), m.group(2)
        decl = re.compile(r"(?:\bconst\s+)?\b%s\s*\*\s*%s\s*;" % (COL_T[col], re.escape(var)))
        body = decl.sub("TG_COLV(%s, %d) %s;" % (COL_T[col], COL_F[col], var), body, count=1)
    return body


# TG_FPROF_DIRS=src/player,src/collision: time every non-inline function
# defined under those directories (gen/fprof.h, gen/fprof_names.txt).
FPROF_DIRS = [d for d in os.environ.get("TG_FPROF_DIRS", "").split(",") if d]
# TG_FPROF_MIN: only bodies at least this many characters (small accessors
# called thousands of times a tick would cost more than they measure)
FPROF_MIN = int(os.environ.get("TG_FPROF_MIN", "600"))
fprof_names = []
CUR_FILE = ""


def emit_fn(name, text, tables, cold_ok=True, whole_cold=False):
    text = text[:text.find("{")] + col_locals(text[text.find("{"):]) if "{" in text else text
    head = fn_head(text)
    if WEAK_RE.search(head):
        if name in STRONG:
            # the strong definition is in another unit: keep a prototype
            proto = WEAK_RE.sub("", head).strip() + ";"
            return "#ifndef __CUDA_ARCH__\n%s\n#endif" % proto if is_variadic(head) else "TG_HD " + proto
        head = WEAK_RE.sub("", head)
        text = head + text[len(fn_head(text)):]
    body = text[len(head):]
    if is_variadic(head):
        return "#ifndef __CUDA_ARCH__\n%s\n#endif" % text
    head_hd = "TG_HD " + head.strip()
    if FPROF_DIRS and any(CUR_FILE.startswith(d) for d in FPROF_DIRS) and "{" in body \
            and not re.search(r"\binline\b", head) and len(body) >= FPROF_MIN:
        # TG_FPROF_DIRS: a scoped cycle counter first in the body (-DTG_FPROF_ON)
        body = body.replace("{", "{ TG_FPROF(%d);" % len(fprof_names), 1)
        fprof_names.append(name)
    if name in OVERRIDES:
        inner = drop_local_static_const(tg_t(body, tables)).strip()[1:-1]
        return "%s {\n#ifdef __CUDA_ARCH__\n%s\n#else\n%s\n#endif\n}" % (head_hd, OVERRIDES[name], inner)
    reason = ("cold file" if whole_cold else cold_reason(name, text)) if cold_ok else None
    body = wrap_voidp(drop_local_static_const(tg_t(body, tables)))
    if not reason:
        return head_hd + " " + body
    # A stable number per function (CRC of its name), so a change to one
    # function's cold status rewrites only its own unit.
    site = zlib.crc32(name.encode()) & 0x7fffffff
    cold_sites.append((site, name, reason))
    m = re.search(r"\b%s\s*\(" % re.escape(name), head)
    ret = re.sub(r"\b(static|inline|extern|__attribute__\s*\(\(.*?\)\))\s*", "",
                 head[:m.start()]).strip()
    if ret == "void":
        dev = "tg_cold(%du); return;" % site
    else:
        dev = "return tg_cold_value<%s>(%du);" % (ret, site)
    # The host never runs the units (the CPU side is the hellstone build), so
    # a cold function is the stub on both sides.
    return "%s { %s }" % (head_hd, dev)


def emit_table(name, text, static, tables):
    text = gd.undesignate(text) if "=" in text else text
    dev = re.sub(r"\b%s\b" % re.escape(name), name + "_d", text, count=1)
    dev = re.sub(r"^\s*(static|extern)\s+", "", dev)
    dev = tg_t_twin(dev, tables)
    link = "static" if static else "extern"
    return "%s\n#ifdef __CUDACC__\n%s __device__ %s\n#endif" % (text, link, dev)


def tg_t_twin(text, tables):
    if not tables:
        return text
    pat = re.compile(r"(?<![\w.>])(%s)\b" % "|".join(sorted(map(re.escape, tables), key=len,
                                                            reverse=True)))
    return pat.sub(lambda m: m.group(1) + "_d", text)


def emit_file(path, its, is_header):
    global CUR_FILE
    CUR_FILE = rel(path)
    env_inits = []
    env_names = []
    local_tables = set(file_tables.get(path, set()))
    tables = (local_tables | set(tables_ext)) - {"__func__"}
    out = ["#include \"tg_full_pre.h\""] if not is_header else []
    last_inc = -1
    for kind, name, text in its:
        if kind == "pp":
            out.append(text)
            if re.match(r"\s*#\s*include\b", text):
                last_inc = len(out)
            continue
        if kind == "fn":
            out.append(emit_fn(name, text, tables, whole_cold=not is_header and cold_file(path)))
            continue
        t = text.strip()
        if kind == "decl" and FN_DECL.match(t):
            # a variadic prototype stays host only (device calls are macros)
            out.append("#ifndef __CUDA_ARCH__\n%s\n#endif" % t if is_variadic(t) else "TG_HD " + t)
            continue
        v = classify_var(t) if kind in ("data", "decl") else None
        if v and not v[1] and set(v[0]) & ENV_GLOBALS:
            out.append(t)
            init = re.search(r"=\s*([^;]+);\s*$", t)
            for nm in v[0]:
                if nm in ENV_GLOBALS:
                    # one copy per env in a buffer full_gpu allocates for the
                    # launch (tg_envbind_all)
                    out.append("#ifdef __CUDACC__\n__device__ static decltype(%s) *%s_dv;\n#endif" % (nm, nm))
                    env_names.append(nm)
                    if init and len(v[0]) == 1:
                        env_inits.append((nm, init.group(1).strip()))
            continue
        if v and v[1] and "=" in t:
            out.append(emit_table(v[0][0], t, v[2], tables))
            continue
        if v and v[1] and v[3] and "=" not in t:
            # extern const declaration: declare the device twin too
            dev = re.sub(r"\b%s\b" % re.escape(v[0][0]), v[0][0] + "_d", t, count=1)
            dev = re.sub(r"^\s*extern\s+", "", dev)
            out.append("%s\n#ifdef __CUDACC__\nextern __device__ %s\n#endif" % (t, dev))
            continue
        if kind == "data" and "=" in t:
            t = gd.undesignate(t)
        out.append(t)
    if env_names:
        uid = len(units) + 1
        out.append("#ifdef __CUDACC__\n__device__ size_t tg_envsize_%d(void)\n{\n    return %s;\n}\n"
                   "__device__ char *tg_envbind_%d(char *p, int n)\n{\n%s    return p;\n}\n"
                   "__device__ void tg_envzero_%d(int t)\n{\n%s}\n#endif" % (
                       uid, " + ".join("((sizeof(%s) + 15) & ~(size_t)15)" % nm for nm in env_names), uid,
                       "".join("    %s_dv = (decltype(%s_dv))p;\n    p += ((sizeof(%s) + 15) & ~(size_t)15) * (size_t)n;\n"
                               % (nm, nm, nm) for nm in env_names), uid,
                       "".join("    memset((void *)&%s_dv[t], 0, sizeof(%s));\n" % (nm, nm) for nm in env_names)))
        ENV_UNITS.append(uid)
    if env_inits:
        # this env's copies of the initialized scratch globals, from
        # tg_envinit_all (gen/hs/envinit.cu) before the first tick
        uid = len(units) + 1
        out.append("#ifdef __CUDACC__\n__device__ void tg_envinit_%d(int t)\n{\n%s\n}\n#endif" % (
            uid, "\n".join("    %s_dv[t] = %s;" % (nm, val) for nm, val in env_inits)))
        ENV_INITS.append(uid)
    if not is_header and last_inc >= 0:
        body = "\n".join(out)
        extra = ["#include \"tg_full_post.h\""]
        if "TG_HINT_STATIC" in body:
            extra.append("#ifdef __CUDA_ARCH__\n#define TG_HINT_STATIC\n#else\n#define TG_HINT_STATIC static\n#endif")
        if "TG_G(" in body:
            extra.append("#ifdef __CUDA_ARCH__\n#define TG_G(g_) (g_##_dv[blockIdx.x * blockDim.x + threadIdx.x])"
                         "\n#else\n#define TG_G(x) x\n#endif")
        for fn, (proto, dev) in sorted(DEVICE_SHIMS.items()):
            if re.search(r"\b%s\s*\(" % fn, body):
                extra.append("#ifdef __CUDA_ARCH__\n%s\n#define %s %s\n#endif" % (proto, fn, dev))
        out.insert(last_inc, "\n".join(extra))
    return "\n".join(out) + "\n"


units = []
for p in unit_files:
    r = rel(p)
    dst = os.path.join(OUT, "hs", r[:-2] + ".cu")
    write_if_changed(dst, "/* Generated by gen_full.py from %s. Do not hand-edit. */\n#define TG_UNIT_ID %d\n"
                     % (r, len(units) + 1) + emit_file(p, items[p], False))
    units.append(r[:-2])
# The device world: tile columns are tg_tiles.h proxies over the shared base
# world plus the env's changed tiles (same layout as the pointers).
WORLD_COLS = [("uint16_t", "tile_type", 0), ("uint16_t", "wall_type", 1), ("tr_liquid_t", "liquid", 2),
              ("uint8_t", "visibility", 3), ("tr_tile_state_t", "state", 4)]


def world_cols(text):
    for ty, nm, f in WORLD_COLS:
        pat = re.compile(r"\n(\s*)%s\s*\*\s*%s;" % (re.escape(ty), nm))
        m = pat.search(text)
        if not m:
            raise SystemExit("gen_full: world.h has no %s *%s" % (ty, nm))
        text = text[:m.start()] + "\n#ifdef __CUDA_ARCH__\n%stg_col<%s, %d> %s;\n#else%s\n#endif" % (
            m.group(1), ty, f, nm, m.group(0)) + text[m.end():]
    k = text.find("typedef struct {\n    int32_t         width;")
    if k < 0:
        k = text.find("typedef struct {\nint32_t width;")
    if k < 0:
        raise SystemExit("gen_full: world.h tr_world_t not found")
    return text[:k] + "#include \"tg_tiles.h\"\n" + text[k:]


for p in hdrs:
    r = rel(p)
    t = emit_file(p, hitems[p], True)
    if r == "include/terraria/world.h":
        t = world_cols(t)
    if r == "include/terraria/tick_sim.h":
        # the scene cache's world identity (biomes.c compares and stores it)
        t, k = re.subn(r"const uint16_t \*tile_type;", "TG_COLV(uint16_t, 0) tile_type;", t)
        if k != 1:
            raise SystemExit("gen_full: tick_sim.h scene cache tile_type not found")
    write_if_changed(os.path.join(OUT, "hs", r), "/* Generated by gen_full.py. */\n" + t)
# .inc files included by headers (layouts) are copied as they are.
for root in (os.path.join(HS, "src"), os.path.join(HS, "include")):
    for dp, _, fs in os.walk(root):
        for f in fs:
            if f.endswith(".inc"):
                p = os.path.join(dp, f)
                write_if_changed(os.path.join(OUT, "hs", rel(p)), open(p, errors="replace").read())
# The per-env initializer of every unit with initialized scratch globals.
write_if_changed(os.path.join(OUT, "hs", "envinit.cu"),
                 "/* Generated by gen_full.py. */\n#include \"tg_full_pre.h\"\n"
                 + "".join("__device__ void tg_envinit_%d(int t);\n" % u for u in ENV_INITS)
                 + "__device__ void tg_envinit_all(int t)\n{\n"
                 + "".join("    tg_envinit_%d(t);\n" % u for u in ENV_INITS) + "}\n"
                 + "".join("__device__ size_t tg_envsize_%d(void);\n__device__ char *tg_envbind_%d(char *p, int n);\n"
                           "__device__ void tg_envzero_%d(int t);\n" % (u, u, u) for u in ENV_UNITS)
                 + "/* Bytes of one env's scratch globals, and binding n envs' copies to a buffer. */\n"
                 + "__device__ size_t tg_envsize_all(void)\n{\n    return 0"
                 + "".join("\n        + tg_envsize_%d()" % u for u in ENV_UNITS) + ";\n}\n"
                 + "__device__ void tg_envbind_all(char *p, int n)\n{\n"
                 + "".join("    p = tg_envbind_%d(p, n);\n" % u for u in ENV_UNITS) + "}\n"
                 + "/* Zero env t's copies (a training env's reset; tg_envinit_all after). */\n"
                 + "__device__ void tg_envzero_all(int t)\n{\n"
                 + "".join("    tg_envzero_%d(t);\n" % u for u in ENV_UNITS) + "}\n")
units.append("envinit")
write_if_changed(os.path.join(OUT, "units.txt"), "\n".join(units) + "\n")
write_if_changed(os.path.join(OUT, "fprof.h"), "#define TG_FPROF_N %d\n" % max(1, len(fprof_names)))
write_if_changed(os.path.join(OUT, "fprof_names.txt"), "".join("%d %s\n" % (k, n) for k, n in enumerate(fprof_names)))
write_if_changed(os.path.join(OUT, "cold_sites.txt"),
                 "".join("%d %s %s\n" % c for c in cold_sites))
print("gen_full: %d units, %d reachable functions, %d cold, %d extern tables"
      % (len(units), len(seen), len(cold_sites), len(tables_ext)))
