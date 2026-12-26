"""The body accessories are modelled on, an average adult, and the places on it that they are worn at."""

import numpy as np
from accessory_shapes import unit
from scipy.ndimage import gaussian_filter1d
from scipy.spatial import cKDTree
from skin_charts import Skin

EAR = ((0.066, 0.848, -0.004), (0.092, 0.935, 0.062))
"""The corners of a box around the left ear, in metres."""
HEAD_MIDDLE = (0.0, 0.925, 0.052)
"""Where directions around the skull are counted from."""
HEAD_STEP = 3
"""How far apart the directions are in which the head is measured, in degrees."""
NAPE = -24.0
"""The elevation, in degrees, below which the neck and the jaw begin."""
DOME_WIDTH = 16.0
"""What of the skull's shape is left out of the dome around it, in degrees."""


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
        rises, turns = np.arange(-90.0, 90.1, HEAD_STEP), np.arange(0.0, 360.0, HEAD_STEP)
        up, around = np.radians(np.meshgrid(rises, turns, indexing="ij"))
        ways = np.stack([np.sin(around) * np.cos(up), np.sin(up), np.cos(around) * np.cos(up)], axis=-1)
        faces = self.faces[~self.is_ear[self.faces].any(axis=1)]
        a, b, c = (self.points[faces[:, corner]] for corner in range(3))
        near = (np.linalg.norm((a + b + c) / 3.0 - HEAD_MIDDLE, axis=1) < 0.24) & (a[:, 1] > HEAD_MIDDLE[1] - 0.2)
        a, first, second = a[near], (b - a)[near], (c - a)[near]
        off = np.array(HEAD_MIDDLE) - a
        turned = np.cross(off, first)
        reached = (second * turned).sum(axis=1)
        ups, starts = np.cross(second, first), np.cross(second, off)
        radii = np.empty(ways.shape[:2])
        for row, way in enumerate(ways):
            size = way @ ups.T
            size = np.where(np.abs(size) < 1e-14, np.inf, size)
            u, v = way @ starts.T / size, way @ turned.T / size
            away = np.where((u >= -1e-6) & (v >= -1e-6) & (u + v <= 1.0 + 1e-6), reached / size, 0.0).max(axis=1)
            radii[row] = np.where(away > 0.04, away, np.nan)
        self._skull = self._filled(radii)
        self._dome = self._over(self._skull)

    @staticmethod
    def _evened(values, width):
        """`values` for every direction from the middle of the head, evened out over `width` degrees."""
        across = 180 // HEAD_STEP
        poles = lambda rows: np.roll(rows, across, axis=1)
        size = min(int(np.ceil(4.0 * width / HEAD_STEP)), len(values) - 1)
        wide = np.concatenate([poles(values[size:0:-1]), values, poles(values[-2 : -size - 2 : -1])])
        even = gaussian_filter1d(wide, width / HEAD_STEP, axis=0)[size : size + len(values)]
        rises = np.radians(np.arange(-90.0, 90.1, HEAD_STEP))
        turned = np.minimum(width / HEAD_STEP / np.maximum(np.cos(rises), 0.02), values.shape[1])
        waves = np.fft.rfftfreq(values.shape[1])[None] * 2.0 * np.pi
        fading = np.exp(-0.5 * (waves * turned[:, None]) ** 2)
        return np.fft.irfft(np.fft.rfft(even, axis=1) * fading, values.shape[1], axis=1)

    @classmethod
    def _filled(cls, radii):
        """`radii` with even values where there are none, which is where the ears were."""
        known = np.isfinite(radii)
        filled = np.where(known, radii, np.nanmedian(radii))
        for width in (24.0, 12.0, 6.0):
            for _ in range(20):
                filled = np.where(known, radii, cls._evened(filled, width))
        return cls._evened(filled, 2.0)

    @classmethod
    def _over(cls, radii):
        """An even dome that `radii` do not reach out of. Below the head it goes on as it is at the nape."""
        nape = int((NAPE + 90.0) / HEAD_STEP)
        radii = np.concatenate([np.repeat(radii[nape : nape + 1], nape, axis=0), radii[nape:]])
        dome = cls._evened(radii, DOME_WIDTH)
        for _ in range(60):
            dome = dome + cls._evened(np.maximum(radii - dome, 0.0), DOME_WIDTH)
        return dome

    @staticmethod
    def _looked_up(values, ways):
        ways = unit(np.asarray(ways, dtype=float))
        row = (np.degrees(np.arcsin(np.clip(ways[..., 1], -1.0, 1.0))) + 90.0) / HEAD_STEP
        column = (np.degrees(np.arctan2(ways[..., 0], ways[..., 2])) % 360.0) / HEAD_STEP
        low = np.clip(row.astype(int), 0, len(values) - 2)
        left = column.astype(int) % values.shape[1]
        up, along = row - low, column - np.floor(column)
        right = (left + 1) % values.shape[1]
        lower = values[low, left] * (1.0 - along) + values[low, right] * along
        upper = values[low + 1, left] * (1.0 - along) + values[low + 1, right] * along
        return lower * (1.0 - up) + upper * up

    def skull(self, ways):
        """How far the skull, without ears, reaches from `HEAD_MIDDLE` in the directions `ways`."""
        return self._looked_up(self._skull, ways)

    def dome(self, ways):
        """How far an even dome around the skull reaches from `HEAD_MIDDLE` in the directions `ways`."""
        return self._looked_up(self._dome, ways)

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
