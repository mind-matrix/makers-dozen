"""Looks along rays at triangles, with nothing but numpy, so that the kit runs anywhere."""

import numpy as np
from scipy.spatial import cKDTree

GROUP = 32
"""How many rays that start near each other are looked along at once."""
AT_ONCE = 4_000_000


def groups_of(starts):
    """Indices of rays in groups that start near each other."""
    waiting = [np.arange(len(starts))]
    while waiting:
        some = waiting.pop()
        if len(some) <= GROUP:
            if len(some):
                yield some
            continue
        axis = np.argmax(np.ptp(starts[some], axis=0))
        order = some[np.argsort(starts[some, axis])]
        waiting += [order[: len(order) // 2], order[len(order) // 2 :]]


def cross(first, second):
    """The cross product along the last axis."""
    x, y, z = first[..., 0], first[..., 1], first[..., 2]
    u, v, w = second[..., 0], second[..., 1], second[..., 2]
    return np.stack([y * w - z * v, z * u - x * w, x * v - y * u], axis=-1)


def first_hits(starts, ways, corners, reach):
    """How far along each ray, whose way has the length 1, the first of the triangles with `corners` is, and which that
    is: infinite and -1 where none is within `reach`, which may differ from ray to ray."""
    distance, hit = np.full(len(starts), np.inf), np.full(len(starts), -1)
    if len(corners) == 0 or len(starts) == 0:
        return distance, hit
    reach = np.broadcast_to(reach, len(starts))
    ends = starts + ways * reach[:, None]
    low, high = corners.min(axis=1), corners.max(axis=1)
    middles = (low + high) / 2.0
    largest = (high - low).max() / 2.0
    tree = cKDTree(middles)
    for rays in groups_of(starts):
        first = np.minimum(starts[rays], ends[rays]).min(axis=0) - 1e-6
        last = np.maximum(starts[rays], ends[rays]).max(axis=0) + 1e-6
        around = np.linalg.norm(last - first) / 2.0 + largest * np.sqrt(3.0)
        near = np.array(tree.query_ball_point((first + last) / 2.0, around), dtype=int)
        near = near[((low[near] <= last) & (high[near] >= first)).all(axis=1)]
        for part in np.array_split(near, len(near) * len(rays) // AT_ONCE + 1):
            if len(part):
                far, which = _nearest(starts[rays], ways[rays], corners[part])
                closer = (far <= reach[rays]) & (far < distance[rays])
                distance[rays[closer]], hit[rays[closer]] = far[closer], part[which[closer]]
    return distance, hit


def _nearest(starts, ways, corners):
    """How far along each ray the closest triangle is, and which."""
    first, second = corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0]
    across = cross(ways[:, None], second[None])
    spread = (across * first[None]).sum(axis=2)
    with np.errstate(divide="ignore", invalid="ignore"):
        inverse = 1.0 / spread
        off = starts[:, None] - corners[None, :, 0]
        u = (off * across).sum(axis=2) * inverse
        over = cross(off, first[None])
        v = (ways[:, None] * over).sum(axis=2) * inverse
        far = (second[None] * over).sum(axis=2) * inverse
        is_hit = (np.abs(spread) > 1e-14) & (u >= -1e-7) & (v >= -1e-7) & (u + v <= 1 + 1e-7) & (far >= 0)
        far = np.where(is_hit, far, np.inf)
    which = far.argmin(axis=1)
    return far[np.arange(len(starts)), which], which
