"""Client for hellstone tick_env: N forked Terraria worlds behind shared memory.

send(idx, actions) writes actions for a group of envs and sends 'S'.
recv(idx) blocks until every env in the group has reported (the result
FIFO carries uint16 env indices). An env whose episode ended answers its
next 'S' with the first observation of a fresh episode (the action is
ignored); `seeds` set before that 'S' seed the new episode's Main.rand.
"""
import mmap
import os
import struct
import subprocess
import numpy as np

HDR = struct.Struct("<8i7q")
INFO_NAMES = ["x", "y", "vx", "vy", "life", "life_max", "dead", "dealt", "kills",
              "taken", "coins", "gel", "dirt", "stone", "wood", "items", "hostiles",
              "nearest_hostile", "err", "ticks", "time", "hits", "day", "slot"]


class TickEnv:
    def __init__(self, binary, n_envs, shm, frame_skip=4, max_steps=1000, seed=1,
                 extra_args=()):
        for f in [shm, shm + ".res"] + [f"{shm}.cmd{i}" for i in range(n_envs)]:
            if os.path.exists(f):
                os.unlink(f)
        self.shm = shm
        self.proc = subprocess.Popen(
            [binary, "--shm", shm, "--envs", str(n_envs), "--frame-skip", str(frame_skip),
             "--max-steps", str(max_steps), *extra_args],
            stdout=subprocess.PIPE, stderr=open(shm + ".log", "w"), text=True)
        line = self.proc.stdout.readline()
        if not line.startswith("READY"):
            raise RuntimeError(f"tick_env did not start: {line!r}")
        self.n = n_envs
        self.res = os.open(shm + ".res", os.O_RDONLY)
        self.cmd = [os.open(f"{shm}.cmd{i}", os.O_WRONLY) for i in range(n_envs)]
        fd = os.open(shm, os.O_RDWR)
        self.mm = mmap.mmap(fd, os.fstat(fd).st_size)
        os.close(fd)
        (_, _, n, self.obs_dim, self.info_dim, self.act_dim, _, _,
         oa, osd, oo, oi, od, oe, ost) = HDR.unpack_from(self.mm, 0)
        buf = np.frombuffer(self.mm, dtype=np.uint8)
        self.actions = buf[oa:oa + 4 * n * self.act_dim].view(np.int32).reshape(n, self.act_dim)
        self.seeds = buf[osd:osd + 4 * n].view(np.int32)
        self.obs = buf[oo:oo + 4 * n * self.obs_dim].view(np.float32).reshape(n, self.obs_dim)
        self.info = buf[oi:oi + 4 * n * self.info_dim].view(np.float32).reshape(n, self.info_dim)
        self.done = buf[od:od + 4 * n].view(np.int32)
        self.err = buf[oe:oe + 4 * n].view(np.int32)
        self.steps = buf[ost:ost + 4 * n].view(np.int32)
        self.rng = np.random.default_rng(seed)
        self.ready = np.zeros(n, dtype=bool)
        self.recv(np.arange(n))

    def _drain(self):
        data = os.read(self.res, 65536)
        idx = np.frombuffer(data[: len(data) // 2 * 2], dtype=np.uint16)
        self.ready[idx] = True
        if len(data) % 2:
            rest = os.read(self.res, 1)
            k = np.frombuffer(data[-1:] + rest, dtype=np.uint16)
            self.ready[k] = True

    def recv(self, idx):
        while not self.ready[idx].all():
            self._drain()
        self.ready[idx] = False

    def send(self, idx, actions):
        """Step the envs in idx. Envs that finished last step start a new
        episode instead (and get a fresh seed)."""
        self.actions[idx, : actions.shape[1]] = actions
        fin = idx[self.done[idx] != 0]
        if len(fin):
            self.seeds[fin] = self.rng.integers(1, 2**31 - 1, len(fin))
        for i in idx:
            os.write(self.cmd[i], b"S")

    def close(self):
        for fd in self.cmd:
            os.close(fd)
        os.close(self.res)
        self.proc.terminate()
        self.proc.wait(timeout=30)
        for f in [self.shm, self.shm + ".res"] + [f"{self.shm}.cmd{i}" for i in range(self.n)]:
            if os.path.exists(f):
                os.unlink(f)
