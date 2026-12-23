"""Finds the eyes, lids, lips and brows on Anny's cage and paints the face joints' weights."""

import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components, dijkstra

MOUTH_CORNER = np.array([0.0255, 0.661, 0.137])
JAW_PIVOT = np.array([0.0, 0.703, 0.052])
ABOVE_AND_UNDER_LIPS = (0.676, 0.646)
ABOVE_LIPS = (0.668, 0.682)
CHEEK = np.array([0.043, 0.692, 0.118])
BROW_INNER = np.array([0.018, 0.750, 0.142])
BROW_OUTER = np.array([0.045, 0.753, 0.128])
LID_REACH = 0.0105


def smoothstep(low, high, value):
    t = np.clip((value - low) / (high - low), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def mirrored(point, side):
    return point * np.array([side, 1.0, 1.0])


class FaceLandmarks:
    """Places on the template body's face. Side 0 is the body's left (+X), side 1 its right."""

    def __init__(self, cage, quads):
        self.cage = cage
        self.quads = quads
        pairs = np.concatenate([quads[:, [k, (k + 1) % 4]] for k in range(4)])
        _, part = connected_components(
            coo_matrix((np.ones(len(pairs)), (pairs[:, 0], pairs[:, 1])), (len(cage), len(cage))), directed=False
        )
        sizes = np.bincount(part)
        order = np.argsort(-sizes)
        self.is_skin = part == order[0]
        self.is_tongue = part == order[1]
        balls = [np.nonzero(part == order[2 + k])[0] for k in range(2)]
        balls.sort(key=lambda vertices: -cage[vertices, 0].mean())
        self.eyeball_vertices = balls
        self.eyes, radii = [], []
        for vertices in balls:
            points = cage[vertices]
            design = np.concatenate([2 * points, np.ones((len(points), 1))], axis=1)
            solution = np.linalg.lstsq(design, (points**2).sum(axis=1), rcond=None)[0]
            self.eyes.append(solution[:3])
            radii.append(np.sqrt(solution[3] + (solution[:3] ** 2).sum()))
        self.eye_radius = float(np.mean(radii))
        print(f"eyes at {np.round(self.eyes, 4).tolist()}, radius {self.eye_radius * 1000:.2f} mm")
        self.is_lower_lip = self._is_lower_lip()
        self.margins = [self._margin(side) for side in range(2)]
        self.lid_middles = []
        for upper, lower in self.margins:
            for line in (upper, lower):
                self.lid_middles.append(line[np.argmin(np.abs(cage[line, 0] - self._eye_x(line)))])

    def _is_lower_lip(self):
        """How much nearer each skin vertex is to the front of the chin than to the skin under the nose, along the skin:
        from 0, on the upper lip, to 1, on the lower. The lips touch, so their places alone do not tell them apart."""
        x, y, z = np.abs(self.cage[:, 0]), self.cage[:, 1], self.cage[:, 2]
        pairs = np.concatenate([self.quads[:, [k, (k + 1) % 4]] for k in range(4)])
        lengths = np.linalg.norm(self.cage[pairs[:, 0]] - self.cage[pairs[:, 1]], axis=1)
        ways = coo_matrix((lengths, pairs.T), (len(self.cage), len(self.cage))).tocsr()
        front = self.is_skin & (x < 0.03) & (z > 0.128)
        above, under = (
            np.minimum(dijkstra(ways, directed=False, indices=np.nonzero(seeds)[0], min_only=True), 1.0)
            for seeds in (front & (np.abs(y - height) < 0.002) for height in ABOVE_AND_UNDER_LIPS)
        )
        return smoothstep(-0.002, 0.002, above - under)

    def _eye_x(self, line):
        return self.eyes[0][0] if self.cage[line[0], 0] > 0 else self.eyes[1][0]

    def _margin(self, side):
        """The upper and lower lid margins as vertices ordered by |x|: the edge loop through the lowest skin vertex of
        the upper lid above the pupil."""
        eye = self.eyes[side]
        offset = self.cage - eye
        distance = np.linalg.norm(offset, axis=1)
        front = self.is_skin & (np.abs(offset[:, 0]) < 0.0022) & (offset[:, 2] > 0.004) & (offset[:, 1] > 0.001)
        front &= (distance > self.eye_radius * 1.01) & (offset[:, 1] < 0.012)
        candidates = np.nonzero(front)[0]
        lowest = offset[candidates, 1].min()
        candidates = candidates[offset[candidates, 1] < lowest + 0.0006]
        start = candidates[np.argmax(offset[candidates, 2])]
        loop = np.array(self._edge_loop(start))
        upper = loop[offset[loop, 1] > np.interp(offset[loop, 0], *self._corner_line(offset[loop]))]
        lower = np.setdiff1d(loop, upper)
        print(f"lid margin {side}: {len(upper)} upper, {len(lower)} lower")
        return tuple(line[np.argsort(np.abs(self.cage[line, 0]))] for line in (upper, lower))

    @staticmethod
    def _corner_line(offsets):
        """The straight line between the corners of the eye, as sorted x and their y."""
        order = np.argsort(offsets[:, 0])
        ends = offsets[order[[0, -1]]]
        return ends[:, 0], ends[:, 1]

    def _edge_loop(self, start):
        """The closed edge loop through `start` that leaves it sideways."""
        quads = self.quads
        neighbours = lambda vertex: {
            int(quad[(k + step) % 4]) for quad in quads[(quads == vertex).any(axis=1)] for k in range(4)
            if quad[k] == vertex for step in (1, 3)
        }
        faces_of = lambda vertex: quads[(quads == vertex).any(axis=1)]
        sideways = lambda other: abs(self.cage[other, 0] - self.cage[start, 0]) / np.linalg.norm(
            self.cage[other] - self.cage[start]
        )
        current = max(neighbours(start), key=sideways)
        loop = [int(start)]
        previous = int(start)
        while current != start and len(loop) < 200:
            loop.append(int(current))
            touching = {int(v) for quad in faces_of(current) if previous in quad for v in quad}
            onward = [v for v in neighbours(current) if v not in touching]
            if len(onward) != 1:
                break
            previous, current = current, onward[0]
        return loop

    def joint_points(self, names):
        """Weights over the cage's vertices that average to each face joint's place, one row per name."""
        rows = np.zeros((len(names), len(self.cage)))
        for row, name in zip(rows, names):
            side = 1 if name.endswith(".R") else 0
            sign = 1.0 - 2.0 * side
            if name.startswith("lid"):
                row[self.eyeball_vertices[side]] = 1.0 / len(self.eyeball_vertices[side])
                continue
            place = {
                "jaw": JAW_PIVOT * np.array([0.0, 1.0, 1.0]),
                "mouthCorner": mirrored(MOUTH_CORNER, sign),
                "cheek": mirrored(CHEEK, sign),
                "browInner": mirrored(BROW_INNER, sign),
                "browOuter": mirrored(BROW_OUTER, sign),
            }[name.split(".")[0]]
            if name == "jaw":
                for half in (1.0, -1.0):
                    distance = np.linalg.norm(self.cage - np.array([half * 0.066, place[1], place[2]]), axis=1)
                    nearest = np.argsort(np.where(self.is_skin, distance, np.inf))[:6]
                    row[nearest] += 1.0 / 12
                continue
            distance = np.linalg.norm(self.cage - place, axis=1)
            nearest = np.argsort(np.where(self.is_skin, distance, np.inf))[:6]
            row[nearest] = 1.0 / 6
        return rows

    def _lid_angle(self, line, eye, x):
        offsets = self.cage[line] - eye
        order = np.argsort(offsets[:, 0])
        angles = np.arctan2(offsets[:, 1], offsets[:, 2])
        return np.interp(x, offsets[order, 0], angles[order])

    def joint_weights(self, points):
        """The face joints' weights at `points`, by joint name."""
        result = {}
        body = self.is_skin if len(points) == len(self.is_skin) else np.ones(len(points), dtype=bool)
        for side, label in enumerate("LR"):
            eye = self.eyes[side]
            sign = 1.0 - 2.0 * side
            upper, lower = self.margins[side]
            offset = points - eye
            top = self._lid_angle(upper, eye, offset[:, 0])
            bottom = self._lid_angle(lower, eye, offset[:, 0])
            middle = self._lid_angle(upper, eye, 0.0) - self._lid_angle(lower, eye, 0.0)
            opening = np.clip((top - bottom) / middle, 0.0, 1.1)
            ends = np.minimum(self.cage[upper, 0].max(), self.cage[lower, 0].max()) - eye[0], max(
                self.cage[upper, 0].min(), self.cage[lower, 0].min()
            ) - eye[0]
            fade = 1.0 - smoothstep(0.0, 0.004, np.maximum(offset[:, 0] - ends[0], ends[1] - offset[:, 0]))
            angle = np.arctan2(offset[:, 1], offset[:, 2])
            in_front = (offset[:, 2] > -0.002) & body & (np.linalg.norm(offset, axis=1) < 0.03)
            above = (angle - top) * self.eye_radius
            below = (bottom - angle) * self.eye_radius
            half = (top + bottom) * 0.5
            result[f"lidUpper.{label}"] = np.where(
                in_front & (angle > half), opening * fade * (1.0 - smoothstep(0.001, LID_REACH, above)), 0.0
            )
            result[f"lidLower.{label}"] = np.where(
                in_front & (angle <= half), opening * fade * (1.0 - smoothstep(0.001, LID_REACH, below)), 0.0
            )
            result[f"mouthCorner.{label}"] = self._blob(points, mirrored(MOUTH_CORNER, sign), 0.017, 0.85) * body
            result[f"cheek.{label}"] = self._blob(points, mirrored(CHEEK, sign), 0.021, 0.8) * body
            result[f"browInner.{label}"] = self._blob(points, mirrored(BROW_INNER, sign), 0.013, 0.8) * body
            result[f"browOuter.{label}"] = self._blob(points, mirrored(BROW_OUTER, sign), 0.016, 0.8) * body
        result["jaw"] = self._jaw(points)
        return result

    @staticmethod
    def _blob(points, centre, width, height):
        distance = np.linalg.norm(points - centre, axis=1)
        return height * (1.0 - smoothstep(0.0, 1.0, distance / (2.0 * width)))

    def _jaw(self, points):
        x, y, z = np.abs(points[:, 0]), points[:, 1], points[:, 2]
        slope = (MOUTH_CORNER[1] - JAW_PIVOT[1]) / (MOUTH_CORNER[2] - JAW_PIVOT[2])
        line = JAW_PIVOT[1] + slope * (z - JAW_PIVOT[2])
        line = np.where(z > MOUTH_CORNER[2] - 0.02, MOUTH_CORNER[1], line)
        drop = line - y
        lips = 1.0 - smoothstep(0.018, 0.034, x)
        lips = lips * smoothstep(0.105, 0.125, z) * (1.0 - smoothstep(*ABOVE_LIPS, y))
        soft = smoothstep(-0.008, 0.016, drop)
        towards_corner = 0.5 * smoothstep(0.004, MOUTH_CORNER[0], x)
        parted = towards_corner + (1.0 - 2.0 * towards_corner) * self.is_lower_lip
        weight = soft * (1.0 - lips) + parted * lips
        weight *= smoothstep(0.045, 0.085, z) * smoothstep(0.592, 0.628, y + 0.35 * (z - 0.10))
        inside = y > 0.55
        if len(points) == len(self.is_tongue):
            weight = np.where(self.is_tongue, 0.9, weight)
        return np.where(inside, weight, 0.0)
