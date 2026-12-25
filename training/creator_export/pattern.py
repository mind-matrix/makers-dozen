"""What the application needs to lay a garment's pattern out again on every body.

Cloth is bound to the skin beneath it, and between two bodies skin slides along itself: the chest of a broad man is not
that of a narrow one, only larger. A picture on the cloth would slide with it and look torn. So the application keeps
the cloth's shape and moves its pattern along it instead, until it lies as evenly as it did here.
"""

import numpy as np

FREE, SLIDES, FIXED = 0, 1, 2
"""What a point of the pattern may do: go anywhere, stay on the rim of its panel, or not move at all."""
BENDS = np.cos(np.radians(35.0))
"""How sharply a rim turns at a corner, whose point must not move."""


class Pattern:
    """The points of a pattern: the distinct pairs of a cage vertex and its place in the texture, `corners`, one per
    corner of `quads`."""

    def __init__(self, quads, corners, is_laid):
        keys = np.concatenate([quads.reshape(-1, 1), np.round(corners.reshape(-1, 2) * 65535).astype(int)], axis=1)
        found, first, ids = np.unique(keys, axis=0, return_index=True, return_inverse=True)
        self.vertices, self.places = found[:, 0], corners.reshape(-1, 2)[first]
        self.quads = ids.reshape(-1, 4)
        self.beside = self._beside()
        self.holds, self.ways = self._rims()
        self.holds[np.unique(self.quads[~is_laid])] = FIXED

    def _edges(self):
        return np.concatenate([self.quads[:, [k, (k + 1) % 4]] for k in range(4)])

    def _beside(self):
        """Up to four neighbours of each point in the order they lie around it, the last one repeated in place of those
        it does not have. A point on a rim has a neighbour on the rim at either end of them."""
        after = [{} for _ in self.places]
        for quad in self.quads:
            for k in range(4):
                if quad[k] != quad[(k + 1) % 4] and quad[k] != quad[(k + 3) % 4]:
                    after[quad[k]][quad[(k + 1) % 4]] = quad[(k + 3) % 4]
        beside = np.tile(np.arange(len(self.places))[:, None], (1, 4))
        for point, following in enumerate(after):
            if not following:
                continue
            starts = set(following) - set(following.values())
            around = [min(starts) if starts else min(following)]
            while around[-1] in following and following[around[-1]] != around[0] and len(around) <= len(following):
                around.append(following[around[-1]])
            if len(around) > 4:
                around = [around[k] for k in np.round(np.linspace(0, len(around) - 1, 4)).astype(int)]
            beside[point] = around + around[-1:] * (4 - len(around))
        return beside

    def _rims(self):
        """What each point may do and, where it slides, along which way."""
        edges = self._edges()
        edges = edges[edges[:, 0] != edges[:, 1]]
        pairs, uses = np.unique(np.sort(edges, axis=1), axis=0, return_counts=True)
        holds, ways = np.full(len(self.places), FREE, dtype=np.uint8), np.zeros((len(self.places), 2))
        rims = {}
        for a, b in pairs[uses == 1]:
            rims.setdefault(a, []).append(b)
            rims.setdefault(b, []).append(a)
        for point, others in rims.items():
            holds[point] = FIXED
            if len(others) != 2:
                continue
            before, after = self.places[point] - self.places[others[0]], self.places[others[1]] - self.places[point]
            before, after = (way / max(np.linalg.norm(way), 1e-12) for way in (before, after))
            if before @ after > BENDS:
                holds[point] = SLIDES
                ways[point] = (before + after) / np.linalg.norm(before + after)
        return holds, ways

    def leans(self, points):
        """How far each point is from the mean of its neighbours by their mean value coordinates (Floater 2003) on the
        cloth at `points`, which would be nowhere if the pattern were flat."""
        at = points[self.vertices]
        apart = at[self.beside] - at[:, None]
        lengths = np.maximum(np.linalg.norm(apart, axis=2), 1e-4)
        cosines = np.einsum("pkc,pkc->pk", apart, np.roll(apart, -1, axis=1)) / (lengths * np.roll(lengths, -1, axis=1))
        halves = np.sqrt((1.0 - cosines).clip(0.0) / (1.0 + cosines).clip(0.01))
        halves[self.beside == np.roll(self.beside, -1, axis=1)] = 0.0
        halves[self.holds == SLIDES, 3] = 0.0
        shares = (halves + np.roll(halves, 1, axis=1)) / lengths
        shares /= np.maximum(shares.sum(axis=1, keepdims=True), 1e-9)
        return self.places - (self.places[self.beside] * shares[..., None]).sum(axis=1)

    def add(self, writer, points, halvings, render_uvs, sources, triangles):
        """Adds the pattern of the cloth at `points`. Each quad was halved `halvings` times, 0 or 1, for drawing it with
        `render_uvs`, whose place each is the mean of up to four points."""
        writer.add("patternVertices", self.vertices.astype(np.uint16))
        writer.add("patternPlaces", self.places.astype(np.float32))
        writer.add("patternBeside", self.beside.astype(np.uint16))
        writer.add("patternHolds", self.holds)
        writer.add("patternWays", self.ways.astype(np.float32))
        writer.add("patternLeans", self.leans(points).astype(np.float32))
        means = np.repeat(self.quads[..., None], 4, axis=2)
        if halvings:
            q = self.quads
            children = np.empty((len(q) * 4, 4, 4), dtype=int)
            for corner in range(4):
                own, after, before = q[:, corner], q[:, (corner + 1) % 4], q[:, (corner + 3) % 4]
                children[corner::4, 0] = own[:, None]
                children[corner::4, 1] = np.stack([own, own, after, after], axis=1)
                children[corner::4, 2] = q
                children[corner::4, 3] = np.stack([own, own, before, before], axis=1)
            means = children
        drawn = np.concatenate([triangles[0::2], triangles[1::2, 2:]], axis=1)
        of_render = np.zeros((len(sources), 4), dtype=int)
        of_render[drawn.ravel()] = means.reshape(-1, 4)
        off = np.abs(self.places[of_render].mean(axis=1) - render_uvs / 65535.0).max()
        assert off < 1e-4, f"the pattern is {off} off what is drawn"
        writer.add("renderPattern", of_render.astype(np.uint16))
