import itertools
import pathlib

import numpy as np
import pytest
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from scipy.spatial import cKDTree

import export_accessories
from container import read_arrays

DATA = pathlib.Path(__file__).resolve().parents[3] / "data/creator"
PIECES = {"hard_hat": 2}
"""How many pieces an accessory is made of, where it is more than one: a hard hat hangs on the harness inside of it."""
NAMES = [name for names in export_accessories.MODULES.values() for name in names]
APART = 0.0008
"""How far apart the parts of an accessory that touch are at most, in metres."""
LONGEST = 0.02
"""The longest side of the triangles that points are strewn on, in metres: long thin ones would get far too many."""
STRAY = 0.0018
"""How far the two surfaces of an accessory are apart at most, in metres: a pixel and a half where one takes the place of
the other."""


class Shipped:
    """The first way in which the accessory `name` is worn, as `data/creator/accessories` holds it."""

    def __init__(self, name):
        self.arrays = read_arrays(DATA / "accessories" / f"{name}.mdca")
        self.prefix = next(key for key in self.arrays if key.endswith("offsets")).removesuffix("offsets")
        self.points = self["pivots"][self["pivotOf"].reshape(-1)] + self["offsets"]
        self.fine = self["triangles"].reshape(-1, 3).astype(np.int64)
        self.coarse = self["coarse"].reshape(-1, 3).astype(np.int64)

    def __getitem__(self, name):
        return self.arrays[self.prefix + name]

    def parts(self):
        """A number for each point that is the same for points that triangles join."""
        _, same = np.unique(np.round(self.points * 1e5).astype(np.int64), axis=0, return_inverse=True)
        same = same.reshape(-1)[self.fine]
        ones, others = np.concatenate([same[:, 0], same[:, 1]]), np.concatenate([same[:, 1], same[:, 2]])
        count = int(same.max()) + 1
        joined = connected_components(coo_matrix((np.ones(len(ones)), (ones, others)), (count, count)))[1]
        return joined[same[:, 0]]


def halved(corners):
    """Triangles no longer than `LONGEST` that cover those with these `corners`, and which of them each is a part of."""
    owners = np.arange(len(corners))
    while True:
        sides = np.linalg.norm(corners - np.roll(corners, -1, axis=1), axis=2)
        is_long = sides.max(axis=1) > LONGEST
        if not is_long.any():
            return corners, owners
        first = sides[is_long].argmax(axis=1)[:, None] + np.arange(3)
        long = np.take_along_axis(corners[is_long], (first % 3)[:, :, None], axis=1)
        middle = (long[:, 0] + long[:, 1]) * 0.5
        halves = [
            np.stack([long[:, 0], middle, long[:, 2]], axis=1),
            np.stack([middle, long[:, 1], long[:, 2]], axis=1),
        ]
        corners = np.concatenate([corners[~is_long], *halves])
        owners = np.concatenate([owners[~is_long], owners[is_long], owners[is_long]])


def strewn(points, triangles, apart=0.0005):
    """Points `apart` from each other, in metres, on `triangles`, and the triangle of each."""
    corners, whole = halved(points[triangles])
    sizes = np.linalg.norm(corners - np.roll(corners, 1, axis=1), axis=2).max(axis=1)
    places, owners = [], []
    counts = np.maximum(np.ceil(sizes / apart), 1).astype(int)
    for count in np.unique(counts):
        chosen = np.flatnonzero(counts == count)
        first, second = np.meshgrid(np.arange(count + 1), np.arange(count + 1), indexing="ij")
        kept = first + second <= count
        shares = np.stack([first[kept], second[kept], count - first[kept] - second[kept]], axis=1) / count
        places.append(np.einsum("sc,tcx->tsx", shares, corners[chosen]).reshape(-1, 3))
        owners.append(np.repeat(whole[chosen], len(shares)))
    return np.concatenate(places), np.concatenate(owners)


def touching(places, parts):
    """Which `parts` have `places` within about `APART` from each other: a table with a row and a column for each."""
    cells = np.unique(np.column_stack([np.floor(places / APART).astype(np.int64), parts]), axis=0)
    cells[:, :3] -= cells[:, :3].min(axis=0) - 1
    span = cells[:, :3].max(axis=0) + 2
    key = lambda at: (at[:, 0] * span[1] + at[:, 1]) * span[2] + at[:, 2]
    keys, count = key(cells), int(parts.max()) + 1
    order = np.argsort(keys)
    table = np.eye(count, dtype=bool)
    for step in itertools.product((-1, 0, 1), repeat=3):
        beside = key(cells[:, :3] + step)
        starts, ends = (np.searchsorted(keys[order], beside, side) for side in ("left", "right"))
        for more in range(int((ends - starts).max())):
            found = starts + more < ends
            table[cells[found, 3], cells[order[starts[found] + more], 3]] = True
    return table


def pieces(shipped):
    """The piece that each part of `shipped` belongs to: parts that touch are one piece."""
    parts = shipped.parts()
    places, owners = strewn(shipped.points, shipped.fine)
    return connected_components(touching(places, parts[owners]), directed=False)[1][parts]


@pytest.mark.parametrize("name", NAMES)
def test_no_part_floats(name):
    assert pieces(Shipped(name)).max() + 1 == PIECES.get(name, 1)


def nearest_in(corners, places):
    """How far each of `places` is from the triangle of `corners` that belongs to it."""
    away = np.full(len(places), np.inf)
    for one in range(3):
        start, along = corners[:, one], corners[:, (one + 1) % 3] - corners[:, one]
        share = ((places - start) * along).sum(axis=1) / np.maximum((along * along).sum(axis=1), 1e-18)
        away = np.minimum(away, np.linalg.norm(start + along * np.clip(share, 0.0, 1.0)[:, None] - places, axis=1))
    first, second, third = corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0], places - corners[:, 0]
    up = np.cross(first, second)
    size = np.maximum((up * up).sum(axis=1), 1e-24)
    one, other = (np.cross(third, second) * up).sum(axis=1) / size, (np.cross(first, third) * up).sum(axis=1) / size
    over = (one >= 0.0) & (other >= 0.0) & (one + other <= 1.0)
    return np.where(over, np.abs((third * up).sum(axis=1)) / np.sqrt(size), away)


def farthest(points, triangles, others):
    """How far the places on `triangles` are from the triangles `others` at most."""
    places = strewn(points, triangles, 0.001)[0]
    around, owners = strewn(points, others, 0.001)
    near = owners[cKDTree(around).query(places, 8, workers=-1)[1]]
    return np.min([nearest_in(points[others[one]], places) for one in near.T], axis=0).max()


@pytest.mark.parametrize("name", NAMES)
def test_the_coarse_surface_follows_the_fine_one(name):
    shipped = Shipped(name)
    assert farthest(shipped.points, shipped.coarse, shipped.fine) < STRAY
    assert farthest(shipped.points, shipped.fine, shipped.coarse) < STRAY
