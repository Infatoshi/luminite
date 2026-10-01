"""Reward functions over tick_env info. Each takes (info, prev) for a group
of envs ([m, info_dim] arrays; prev is the previous step's info for the
same envs) and returns (reward [m] float32, terminal [m] bool)."""
import numpy as np

from envclient import INFO_NAMES

I = {n: k for k, n in enumerate(INFO_NAMES)}


def combat_v1(info, prev):
    dealt, kills = info[:, I["dealt"]], info[:, I["kills"]]
    taken, dead = info[:, I["taken"]], info[:, I["dead"]]
    r = 0.1 * dealt + 1.0 * kills - 0.05 * taken - 2.0 * dead
    return r.astype(np.float32), dead > 0


def combat_v2(info, prev):
    """v1 plus pickups and potential-based shaping toward the nearest
    hostile (a closer slime is worth a little; moving away costs it back)."""
    r, t = combat_v1(info, prev)
    d_now, d_prev = info[:, I["nearest_hostile"]], prev[:, I["nearest_hostile"]]
    both = (d_now >= 0) & (d_prev >= 0)
    approach = np.where(both, np.clip(d_prev - d_now, -2, 2), 0.0)
    pick = (np.clip(info[:, I["gel"]] - prev[:, I["gel"]], 0, 5)
            + 0.02 * np.clip(info[:, I["coins"]] - prev[:, I["coins"]], 0, 50))
    return (r + 0.02 * approach + 0.2 * pick).astype(np.float32), t


def hunt_v3(info, prev):
    """Kills and damage plus strong potential-based shaping toward the
    nearest monster (0.1 per tile closed, paid back when moving away)."""
    r, t = combat_v1(info, prev)
    d_now, d_prev = info[:, I["nearest_hostile"]], prev[:, I["nearest_hostile"]]
    both = (d_now >= 0) & (d_prev >= 0)
    approach = np.where(both, np.clip(d_prev - d_now, -3, 3), 0.0)
    return (r + 0.1 * approach).astype(np.float32), t


def travel_v1(info, prev):
    """Rightward progress in tiles, plus kills and damage on the way."""
    r, t = combat_v1(info, prev)
    dx = np.clip(info[:, I["x"]] - prev[:, I["x"]], -4, 4)
    return (r + 0.05 * dx).astype(np.float32), t


def hunt_v4(info, prev):
    """hunt_v3 minus 1 when the step ends on an unported path (hitting a
    critter, cutting grass that drops bait): with tile updates off these
    are mostly the agent's doing."""
    r, t = hunt_v3(info, prev)
    return (r - 1.0 * info[:, I["err"]]).astype(np.float32), t


def hunt_v5(info, prev):
    """hunt_v4 plus 0.3 for every landed hit (denser credit for swings)."""
    r, t = hunt_v4(info, prev)
    return (r + 0.3 * info[:, I["hits"]]).astype(np.float32), t


REWARDS = {"hunt_v5": hunt_v5, "hunt_v4": hunt_v4, "combat_v1": combat_v1, "combat_v2": combat_v2, "hunt_v3": hunt_v3,
           "travel_v1": travel_v1}
