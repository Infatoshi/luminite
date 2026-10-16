"""Client for hellstone tick_env: N forked Terraria worlds behind shared memory.

The envs form `groups` contiguous groups (tick_env --groups) that step as
a whole. send(idx, actions) writes actions for one or more whole groups
and wakes them (one futex wake per group); recv(idx) waits until those
groups have reported (one futex wait per group). An env whose episode
ended answers its next step with the first observation of a fresh episode
(the action is ignored); `seeds` set before that step seed the new
episode's Main.rand.
"""
import ctypes
import mmap
import os
import struct
import subprocess
import numpy as np

HDR = struct.Struct("<8i7qi4x2q")
SYNC = 64  # bytes per group: uint32 gen, int32 pending, uint32 fin
SYS_FUTEX, FUTEX_WAIT, FUTEX_WAKE = 202, 0, 1
INFO_NAMES = ["x", "y", "vx", "vy", "life", "life_max", "dead", "dealt", "kills",
              "taken", "coins", "gel", "dirt", "stone", "wood", "items", "hostiles",
              "nearest_hostile", "err", "ticks", "time", "hits", "day", "slot"]
_libc = ctypes.CDLL(None, use_errno=True)
_libc.syscall.restype = ctypes.c_long


class _Timespec(ctypes.Structure):
    _fields_ = [("tv_sec", ctypes.c_long), ("tv_nsec", ctypes.c_long)]


_SECOND = _Timespec(1, 0)


class TickEnv:
    def __init__(self, binary, n_envs, shm, frame_skip=4, max_steps=1000, seed=1,
                 extra_args=(), groups=None):
        groups = groups or min(2, n_envs)
        for f in [shm, shm + ".log"]:
            if os.path.exists(f):
                os.unlink(f)
        self.shm = shm
        self.proc = subprocess.Popen(
            [binary, "--shm", shm, "--envs", str(n_envs), "--groups", str(groups),
             "--frame-skip", str(frame_skip), "--max-steps", str(max_steps), *extra_args],
            stdout=subprocess.PIPE, stderr=open(shm + ".log", "w"), text=True)
        line = self.proc.stdout.readline()
        if not line.startswith("READY"):
            raise RuntimeError(f"tick_env did not start: {line!r}")
        self.n = n_envs
        fd = os.open(shm, os.O_RDWR)
        self.mm = mmap.mmap(fd, os.fstat(fd).st_size)
        os.close(fd)
        (_, version, n, self.obs_dim, self.info_dim, self.act_dim, _, _,
         oa, osd, oo, oi, od, oe, ost, self.groups, osy, _) = HDR.unpack_from(self.mm, 0)
        if version != 2 or self.groups != groups:
            raise RuntimeError(f"tick_env version {version} groups {self.groups}")
        buf = np.frombuffer(self.mm, dtype=np.uint8)
        self.actions = buf[oa:oa + 4 * n * self.act_dim].view(np.int32).reshape(n, self.act_dim)
        self.seeds = buf[osd:osd + 4 * n].view(np.int32)
        self.obs = buf[oo:oo + 4 * n * self.obs_dim].view(np.float32).reshape(n, self.obs_dim)
        self.info = buf[oi:oi + 4 * n * self.info_dim].view(np.float32).reshape(n, self.info_dim)
        self.done = buf[od:od + 4 * n].view(np.int32)
        self.err = buf[oe:oe + 4 * n].view(np.int32)
        self.steps = buf[ost:ost + 4 * n].view(np.int32)
        sync = buf[osy:osy + SYNC * self.groups].view(np.uint32).reshape(self.groups, SYNC // 4)
        self.gen, self.pending, self.fin = sync[:, 0], sync[:, 1].view(np.int32), sync[:, 2]
        base = sync.ctypes.data
        self.gen_addr = [base + g * SYNC for g in range(self.groups)]
        self.fin_addr = [base + g * SYNC + 8 for g in range(self.groups)]
        # env i is in group i * groups // n (tick_env's env_group)
        self.group_of = np.arange(n) * self.groups // n
        self.group_size = np.bincount(self.group_of, minlength=self.groups)
        self.group_start = np.concatenate([[0], np.cumsum(self.group_size)])
        self.rng = np.random.default_rng(seed)
        self.recv(np.arange(n))

    def _groups(self, idx):
        """The groups idx covers; idx must be whole contiguous groups."""
        g0, g1 = int(self.group_of[idx[0]]), int(self.group_of[idx[-1]])
        if (len(idx) != self.group_start[g1 + 1] - self.group_start[g0]
                or idx[0] != self.group_start[g0]):
            raise ValueError("send/recv take whole groups")
        return range(g0, g1 + 1)

    def recv(self, idx):
        for g in self._groups(idx):
            while True:
                f = int(self.fin[g])
                if f == int(self.gen[g]):
                    break
                _libc.syscall(SYS_FUTEX, ctypes.c_void_p(self.fin_addr[g]), FUTEX_WAIT,
                              ctypes.c_uint32(f), ctypes.byref(_SECOND), None, 0)
                if self.proc.poll() is not None:
                    raise RuntimeError(f"tick_env exited {self.proc.returncode}")

    def send(self, idx, actions):
        """Step the groups in idx. Envs that finished last step start a new
        episode instead (and get a fresh seed)."""
        self.actions[idx, : actions.shape[1]] = actions
        fin = idx[self.done[idx] != 0]
        if len(fin):
            self.seeds[fin] = self.rng.integers(1, 2**31 - 1, len(fin))
        for g in self._groups(idx):
            self.pending[g] = self.group_size[g]
            self.gen[g] += 1
            _libc.syscall(SYS_FUTEX, ctypes.c_void_p(self.gen_addr[g]), FUTEX_WAKE, 2,
                          None, None, 0)

    def close(self):
        self.proc.terminate()
        self.proc.wait(timeout=30)
        if os.path.exists(self.shm):
            os.unlink(self.shm)
