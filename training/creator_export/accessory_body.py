"""The body accessories are modelled on, an average adult, and the places on it that they are worn at."""

import numpy as np
from accessory_shapes import unit
from scipy.spatial import cKDTree
from skin_charts import Skin

EAR = ((0.066, 0.848, -0.004), (0.092, 0.935, 0.062))
"""The corners of a box around the left ear, in metres."""
HEAD_MIDDLE = (0.0, 0.925, 0.052)
"""Where directions around the skull are counted from."""


class Adult(Skin):
    """The average adult with the ground at its feet left where the body space has it: about 0.8 m below the origin."""

    def __init__(self, body):
        super().__init__(body)
        self.tree = cKDTree(self.points)
        self.joints = body["surfaceJoints"].astype(int)
        self.weights = body["surfaceWeights"].astype(float)
        self.has_faces = np.zeros(len(self.points), dtype=bool)
        self.has_faces[self.faces] = True
        inside = lambda box: ((self.points > box[0]) & (self.points < box[1])).all(axis=1)
        flipped = [(-EAR[1][0], *EAR[0][1:]), (-EAR[0][0], *EAR[1][1:])]
        self.is_ear = inside(EAR) | inside(flipped)
        self._measure_skull()

    def nearest(self, points, count=1):
        """The indices of the points of the skin closest to `points`."""
        return self.tree.query(points, count)[1]

    def reach(self, start, way, is_first=False):
        """How far the skin is from `start` along `way`, where that crosses it last or first; not a number where it does
        not."""
        way = unit(np.asarray(way, dtype=float))
        a, b, c = (self.points[self.faces[:, corner]] for corner in range(3))
        first, second = b - a, c - a
        across = np.cross(way, second)
        size = (first * across).sum(axis=1)
        size = np.where(np.abs(size) < 1e-14, np.inf, size)
        off = np.asarray(start, dtype=float) - a
        u = (off * across).sum(axis=1) / size
        turned = np.cross(off, first)
        v = turned @ way / size
        away = (second * turned).sum(axis=1) / size
        hits = away[(u >= 0.0) & (v >= 0.0) & (u + v <= 1.0) & (away > 1e-6)]
        return (hits.min() if is_first else hits.max()) if len(hits) else np.nan

    def _measure_skull(self):
        middle = np.array(HEAD_MIDDLE)
        head = np.flatnonzero(
            (self.points[:, 1] > middle[1] - 0.13)
            & ~self.is_ear
            & (np.abs(self.points[:, 0]) < 0.1)
            & (self.points[:, 2] > -0.08)
        )
        off = self.points[head] - middle
        self._skull_radii = np.linalg.norm(off, axis=1)
        self._skull_ways = cKDTree(off / self._skull_radii[:, None])

    def skull(self, ways, evenness=0.10):
        """How far the skull, without ears, reaches from `HEAD_MIDDLE` in the directions `ways`, evened out over
        `evenness` radians."""
        ways = unit(np.asarray(ways, dtype=float))
        flat = ways.reshape(-1, 3)
        away, near = self._skull_ways.query(flat, 160)
        radii = self._skull_radii[near]
        close = np.exp(-((away / evenness) ** 2) * 2.0) + 1e-9
        outer = np.where(away < np.maximum(0.02, away[:, 6:7]), radii, 0.0).max(axis=1, keepdims=True)
        close = close * (radii > outer * 0.93)
        return ((radii * close).sum(axis=1) / np.maximum(close.sum(axis=1), 1e-12)).reshape(ways.shape[:-1])

    def touch(self, start, way):
        """The place where the line from `start` along `way` first meets the skin, and the way that faces there."""
        point = np.asarray(start, dtype=float) + unit(np.asarray(way, dtype=float)) * self.reach(start, way, True)
        return point, unit(self.normals[self.nearest(point, 6)].mean(axis=0))

    def around(self, middle, along, front, count=48, is_first=True, evenness=2):
        """The places where the skin around `middle` crosses the plane square to `along`, counter-clockwise from the
        direction `front` for a viewer that `along` points to, with the ways out."""
        along = unit(np.asarray(along, dtype=float))
        ahead = unit(front - along * (np.asarray(front, dtype=float) @ along))
        turns = np.linspace(0.0, 2.0 * np.pi, count, endpoint=False)
        ways = ahead * np.cos(turns)[:, None] + np.cross(along, ahead) * np.sin(turns)[:, None]
        away = np.array([self.reach(middle, way, is_first) for way in ways])
        known = np.flatnonzero(np.isfinite(away))
        away = np.interp(np.arange(count), known, away[known], period=count)
        for _ in range(evenness):
            away = away * 0.5 + (np.roll(away, 1) + np.roll(away, -1)) * 0.25
        return np.asarray(middle) + ways * away[:, None], ways
