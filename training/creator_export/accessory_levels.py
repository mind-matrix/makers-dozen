"""Makes a coarser mesh of the same vertices for when an accessory is small on the screen."""

import heapq

import numpy as np
from accessory_shapes import unit
from scipy.spatial import cKDTree

STRAY = 0.0006
"""How far a point that moves gets from the planes of the triangles it stood for at most, in metres: half a pixel where
the coarser surface takes the place of the fine one, which is where a metre covers `FINE_FROM` pixels in
`CharacterModel.cpp`. In between its points the surface strays up to three times as far."""
SHARE_OF_GAP = 0.35
"""How much of the way to the next layer a surface may stray. Below a half, two layers never touch."""
REACH = 0.003
"""How far off another layer is looked for, in metres."""
TOUCHING = 1e-7
"""How far off a triangle is at most, in metres, that has the place in its edge."""
LEAST_TURN = np.cos(np.radians(50.0))
"""How much a triangle may turn at most when one of its corners moves."""
EDGE_WEIGHT = 0.02
"""How strongly what it costs to move a point grows with how far it moves, against how far that is from its faces."""


def planes_of(corners):
    """The quadric of the plane of each triangle, weighed by its area."""
    crossed = np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0])
    areas = np.linalg.norm(crossed, axis=1)
    normals = crossed / np.maximum(areas, 1e-18)[:, None]
    planes = np.concatenate([normals, -(normals * corners[:, 0]).sum(axis=1, keepdims=True)], axis=1)
    return planes[:, :, None] * planes[:, None, :] * areas[:, None, None]


def gaps(places, normals, corners, own):
    """How far it is from each of `places` along its normal, to either side, to a triangle of `corners` that is not
    among its `own`, one row of numbers for each place. At most `REACH`."""
    middles = corners.mean(axis=1)
    radii = np.linalg.norm(corners - middles[:, None], axis=2).max(axis=1) + REACH
    near = cKDTree(places).query_ball_point(middles, radii)
    faces = np.repeat(np.arange(len(corners)), [len(one) for one in near])
    at = np.concatenate([np.asarray(one, dtype=int) for one in near])
    foreign = (own[at] != faces[:, None]).all(axis=1)
    faces, at = faces[foreign], at[foreign]
    a, ab, ac = corners[faces, 0], corners[faces, 1] - corners[faces, 0], corners[faces, 2] - corners[faces, 0]
    way = normals[at]
    side = np.cross(way, ac)
    across = (ab * side).sum(axis=1)
    safe = np.where(np.abs(across) < 1e-15, 1e-15, across)
    start = places[at] - a
    u = (start * side).sum(axis=1) / safe
    turned = np.cross(start, ab)
    v = (way * turned).sum(axis=1) / safe
    away = np.abs((ac * turned).sum(axis=1) / safe)
    hits = (away > TOUCHING) & (np.abs(across) > 1e-15) & (u > -1e-6) & (v > -1e-6) & (u + v < 1.0 + 1e-6)
    result = np.full(len(places), REACH)
    np.minimum.at(result, at[hits], away[hits])
    return result


def distances(places, corners):
    """How far each of `places` is from each of the triangles `corners`."""
    a, b, c = corners[None, :, 0], corners[None, :, 1], corners[None, :, 2]
    p = places[:, None]
    dot = lambda one, other: (one * other).sum(axis=-1)
    normal = np.cross(b - a, c - a)
    size = np.maximum(dot(normal, normal), 1e-30)
    inside = np.ones((len(places), corners.shape[0]), dtype=bool)
    nearest = np.full(inside.shape, np.inf)
    for start, end in ((a, b), (b, c), (c, a)):
        edge = end - start
        inside &= dot(np.cross(edge, p - start), normal) >= 0.0
        share = np.clip(dot(p - start, edge) / np.maximum(dot(edge, edge), 1e-30), 0.0, 1.0)
        nearest = np.minimum(nearest, np.linalg.norm(p - start - edge * share[..., None], axis=-1))
    return np.where(inside, np.abs(dot(p - a, normal)) / np.sqrt(size), nearest)


def distances_to_lines(places, starts, ends):
    """How far each of `places` is from the closest of the lines from `starts` to `ends`."""
    edge = ends - starts
    share = np.clip(
        ((places[:, None] - starts) * edge).sum(axis=2) / np.maximum((edge * edge).sum(axis=1), 1e-30), 0.0, 1.0
    )
    return np.linalg.norm(places[:, None] - starts - edge * share[..., None], axis=2).min(axis=1)


class Simplifier:
    """Takes one point after the other out of a mesh and moves the corners there to a neighbour. The surface as it was,
    known by samples of it, stays close to what is left, each sample by the room it has."""

    def __init__(self, spots, mesh, materials):
        self.spots, self.mesh = spots, mesh
        self.is_there = np.ones(len(mesh), dtype=bool)
        self.around = [set() for _ in spots]
        for face, corners in enumerate(mesh.tolist()):
            for corner in corners:
                self.around[corner].add(face)
        corners = spots[mesh]
        ups = np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0])
        self.facing = unit(ups)
        smooth = np.zeros_like(spots)
        for corner in range(3):
            np.add.at(smooth, mesh[:, corner], ups)
        shares = np.array([[1 / 3, 1 / 3, 1 / 3], [0.5, 0.5, 0.0], [0.0, 0.5, 0.5], [0.5, 0.0, 0.5]])
        inner = np.einsum("sc,fcx->fsx", shares, corners).reshape(-1, 3)
        beside = np.full((len(spots), max(map(len, self.around), default=1)), -1)
        for spot, faces in enumerate(self.around):
            beside[spot, : len(faces)] = sorted(faces)
        count = len(mesh) * len(shares)
        own = np.full((count + len(spots), max(beside.shape[1], 1)), -1)
        own[:count, 0] = np.repeat(np.arange(len(mesh)), len(shares))
        own[count:] = beside
        self.samples = np.concatenate([inner, spots])
        normals = np.concatenate([np.repeat(self.facing, len(shares), axis=0), unit(smooth)])
        self.rooms = np.minimum(gaps(self.samples, normals, corners, own) * SHARE_OF_GAP, STRAY)
        self.held = [set(range(face * len(shares), (face + 1) * len(shares))) for face in range(len(mesh))]
        for spot, faces in enumerate(self.around):
            if faces:
                self.held[min(faces)].add(count + spot)
        self.rims = self._rims(materials)
        self.lined = {edge: [spots[list(edge)].mean(axis=0)] for edge in self.rims}
        self.quadrics = np.zeros((len(spots), 4, 4))
        planes = planes_of(corners)
        for corner in range(3):
            np.add.at(self.quadrics, mesh[:, corner], planes)

    def _rims(self, materials):
        """The edges at which a sheet ends, folds onto itself or changes its material."""
        beside = {}
        for face, corners in enumerate(self.mesh.tolist()):
            for start, end in zip(corners, corners[1:] + corners[:1]):
                beside.setdefault((min(start, end), max(start, end)), []).append(face)
        return {edge for edge, faces in beside.items() if len(faces) != 2 or materials[faces[0]] != materials[faces[1]]}

    def neighbours(self, spot):
        return {corner for face in self.around[spot] for corner in self.mesh[face].tolist()} - {spot}

    def _rims_at(self, spot):
        return [
            edge for edge in ((min(spot, one), max(spot, one)) for one in self.neighbours(spot)) if edge in self.rims
        ]

    def cost(self, gone, stays):
        place = np.append(self.spots[stays], 1.0)
        away = self.spots[gone] - self.spots[stays]
        return place @ (self.quadrics[gone] + self.quadrics[stays]) @ place + EDGE_WEIGHT * 1e-6 * (away @ away)

    def take(self, gone, stays):
        """Moves the corners at the point `gone` to `stays`. Returns whether that is allowed and done."""
        shared = self.around[gone] & self.around[stays]
        if not shared or len(self.neighbours(gone) & self.neighbours(stays)) != len(shared):
            return False
        rims = self._rims_at(gone)
        joint = (min(gone, stays), max(gone, stays))
        if rims and (joint not in self.rims or len(rims) != 2):
            return False
        faces = sorted(self.around[gone] - shared)
        if not faces:
            return False
        moved = self.mesh[faces]
        moved = np.where(moved == gone, stays, moved)
        corners = self.spots[moved]
        facing = unit(np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0]))
        if ((facing * self.facing[faces]).sum(axis=1) < LEAST_TURN).any():
            return False
        held = np.array(sorted(set().union(*(self.held[face] for face in self.around[gone]))), dtype=int)
        away = distances(self.samples[held], corners)
        if (away.min(axis=1) > self.rooms[held]).any():
            return False
        if rims and not self._follow(rims, joint, gone, stays):
            return False
        for face in shared:
            self.is_there[face] = False
            self.held[face] = set()
            for corner in self.mesh[face]:
                self.around[corner].discard(face)
        self.mesh[faces] = moved
        for face in faces:
            self.held[face] = set()
            self.around[stays].add(face)
        self.around[gone] = set()
        for sample, nearest in zip(held.tolist(), away.argmin(axis=1).tolist()):
            self.held[faces[nearest]].add(sample)
        self.quadrics[stays] += self.quadrics[gone]
        return True

    def _follow(self, rims, joint, gone, stays):
        """Takes the point `gone` out of the line of edges `rims`, unless that strays too far from where it was."""
        other = next(edge for edge in rims if edge != joint)
        end = other[0] if other[1] == gone else other[1]
        straight = (min(end, stays), max(end, stays))
        if straight in self.rims or end == stays:
            return False
        places = np.array(self.lined[joint] + self.lined[other] + [self.spots[gone]])
        if (distances_to_lines(places, self.spots[[end]], self.spots[[stays]]) > STRAY).any():
            return False
        for edge in (joint, other):
            self.rims.discard(edge)
            del self.lined[edge]
        self.rims.add(straight)
        self.lined[straight] = list(places)
        return True

    def reduce(self, goal):
        """Takes points out, the least important first, until no more than `goal` triangles are left or none can go."""
        queue = []

        def offer(spot):
            for other in self.neighbours(spot):
                heapq.heappush(queue, (self.cost(spot, other), spot, other))
                heapq.heappush(queue, (self.cost(other, spot), other, spot))

        for spot in range(len(self.spots)):
            for other in self.neighbours(spot):
                heapq.heappush(queue, (self.cost(spot, other), spot, other))
        count = int(self.is_there.sum())
        while queue and count > goal:
            cost, gone, stays = heapq.heappop(queue)
            if not self.around[gone] or not self.around[stays] or stays not in self.neighbours(gone):
                continue
            if self.cost(gone, stays) > cost * (1.0 + 1e-9) + 1e-18:
                continue
            before = len(self.around[gone] & self.around[stays])
            if self.take(gone, stays):
                count -= before
                offer(stays)


def coarser(points, normals, materials, faces, share):
    """The triangles of a mesh that looks like that of `faces` from afar, with corners among the same `points`. It has
    about `share` as many, or more where fewer would stray too far. Each keeps to one of the `materials` of the
    points."""
    _, first, place = np.unique(np.round(points * 1e7).astype(np.int64), axis=0, return_index=True, return_inverse=True)
    spots, place = points[first], place.reshape(-1)
    mesh = place[faces]
    whole = (mesh[:, 0] != mesh[:, 1]) & (mesh[:, 1] != mesh[:, 2]) & (mesh[:, 2] != mesh[:, 0])
    mesh, owner = mesh[whole], np.flatnonzero(whole)
    simplifier = Simplifier(spots, mesh.copy(), materials[faces[owner, 0]])
    simplifier.reduce(int(len(faces) * share))
    order = np.argsort(place, kind="stable")
    at = np.searchsorted(place[order], np.arange(len(spots) + 1))
    result = []
    for face in np.flatnonzero(simplifier.is_there):
        corners = []
        for corner, spot in enumerate(simplifier.mesh[face]):
            choices = order[at[spot] : at[spot + 1]]
            origin = faces[owner[face], corner]
            fit = normals[choices] @ normals[origin] - 4.0 * (materials[choices] != materials[origin])
            corners.append(choices[np.argmax(fit)])
        result.append(corners)
    return np.array(result)
