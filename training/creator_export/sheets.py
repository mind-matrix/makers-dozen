"""Builds cages out of sheets: grids of vertices joined by quads, each with a place of its own in one texture."""

import dataclasses

import cv2
import numpy as np
from scipy.sparse import csr_matrix

from cuts import push_pull
from export_body import ambient_occlusion
from export_skins import rasterize
from subdivision import render_vertices, subdivide, subdivide_corners

GUTTER = 3.0


@dataclasses.dataclass(frozen=True)
class Chart:
    """The place of a sheet in the texture, in texels from the left and the top."""

    left: float
    top: float
    right: float
    bottom: float

    def at(self, u, v, size):
        low = np.array([self.left + GUTTER, self.top + GUTTER])
        high = np.array([self.right - GUTTER, self.bottom - GUTTER])
        return (low + np.stack([u, v], axis=-1) * (high - low)) / size


class Cage:
    """Vertices and quads, each quad with texture coordinates at its corners and the number of the part it is of."""

    def __init__(self, size):
        self.size = size
        self.points, self.quads, self.corners, self.parts = [], [], [], []

    def add(self, points):
        """Adds `points` of any shape by three and gives their numbers, in the same shape."""
        points = np.asarray(points, dtype=float)
        first = len(self.points)
        self.points.extend(points.reshape(-1, 3))
        return np.arange(first, len(self.points)).reshape(points.shape[:-1])

    def sheet(self, grid, chart, part, flip=False, u=None, v=None):
        """Joins the vertices `grid`, by row and column, into quads. `u` and `v` are how far along the chart the columns
        and the rows are, from 0 to 1; evenly when left out."""
        rows, columns = grid.shape
        u = np.linspace(0, 1, columns) if u is None else np.asarray(u, dtype=float)
        v = np.linspace(0, 1, rows) if v is None else np.asarray(v, dtype=float)
        uvs = chart.at(*np.meshgrid(u, v), self.size)
        for row in range(rows - 1):
            for column in range(columns - 1):
                around = [(row, column), (row, column + 1), (row + 1, column + 1), (row + 1, column)]
                around = around[::-1] if flip else around
                self.quad([grid[place] for place in around], [uvs[place] for place in around], part)

    def quad(self, vertices, uvs, part):
        self.quads.append(vertices)
        self.corners.append(uvs)
        self.parts.append(part)

    def finish(self):
        """The arrays of the vertices, quads, their corners' texture coordinates and their parts."""
        return np.array(self.points), np.array(self.quads), np.array(self.corners), np.array(self.parts)


class Surface:
    """A cage refined by one step, and pictures of it in its texture."""

    def __init__(self, points, quads, corners, size):
        self.size = size
        self.stencils, self.quads = subdivide(len(points), quads)
        self.sources, uvs, self.triangles = render_vertices(self.quads, subdivide_corners(corners))
        self.uvs = uvs / 65535.0
        self.points = self.stencils @ points
        faces = self.sources[self.triangles]
        crosses = np.cross(
            self.points[faces[:, 1]] - self.points[faces[:, 0]], self.points[faces[:, 2]] - self.points[faces[:, 0]]
        )
        normals = np.zeros_like(self.points)
        for corner in range(3):
            np.add.at(normals, faces[:, corner], crosses)
        self.normals = normals / np.maximum(np.linalg.norm(normals, axis=1, keepdims=True), 1e-12)
        self.faces = faces

    def picture(self, values):
        """`values` of the refined vertices as an image, and which of its texels show any."""
        values = values.reshape(len(values), -1)
        channels = values.shape[1]
        values = np.concatenate([values, values], axis=1) if channels == 1 else values
        image, covered = rasterize(self.uvs, self.triangles, values[self.sources], self.size)
        return push_pull(image.astype(np.float64), covered.astype(np.float64))[..., :channels], covered

    def of_cage(self, values):
        """`values` of the cage's vertices as an image."""
        return self.picture(self.stencils @ values.reshape(len(values), -1))[0]

    def occlusion(self, blockers):
        """The share of the sky every texel sees past this surface and the mesh `blockers`."""
        return self.picture(ambient_occlusion(self.points, self.normals, self.faces, blockers))[0][..., 0]


def bumps(height, places):
    """A normal texture for the relief `height`, over a surface whose texels are at `places`, both in metres."""
    across = np.linalg.norm(np.gradient(places, axis=1), axis=2)
    down = np.linalg.norm(np.gradient(places, axis=0), axis=2)
    usual = np.median(across[across > 1e-6])
    slope_across = np.gradient(height, axis=1) / np.maximum(across, 0.4 * usual)
    slope_down = np.gradient(height, axis=0) / np.maximum(down, 0.4 * usual)
    normals = np.stack([-slope_across, slope_down, np.ones_like(height)], axis=-1)
    normals /= np.linalg.norm(normals, axis=2, keepdims=True)
    return np.uint8(np.clip(normals * 127.5 + 128.0, 0, 255))


def grain(size, reach, seed):
    """Random values about 0 whose spread is 1 and that are alike within `reach` texels."""
    noise = np.random.default_rng(seed).normal(size=(size, size)).astype(np.float32)
    noise = cv2.GaussianBlur(noise, (0, 0), reach) if reach > 0 else noise
    return noise / noise.std()


def curve(points, places):
    """A smooth curve through `points`, at `places` from 0 to 1 of its length measured from point to point."""
    from scipy.interpolate import PchipInterpolator

    points = np.asarray(points, dtype=float)
    steps = np.linalg.norm(np.diff(points, axis=0), axis=1)
    along = np.concatenate([[0.0], np.cumsum(steps)]) / steps.sum()
    return PchipInterpolator(along, points)(places)


def mirrored(points, quads, corners):
    """The cage and its mirror image on the other side of the body."""
    count = len(points)
    other = points * np.array([-1.0, 1.0, 1.0])
    return (
        np.concatenate([points, other]),
        np.concatenate([quads, quads[:, ::-1] + count]),
        np.concatenate([corners, corners[:, ::-1]]),
    )


def spread(pushes, quads, steps):
    """`pushes` with each reaching the vertices around it, never made smaller."""
    pairs = np.concatenate([quads[:, [k, (k + 1) % 4]] for k in range(4)])
    pairs = np.concatenate([pairs, pairs[:, ::-1]])
    near = csr_matrix((np.ones(len(pairs)), pairs.T), (len(pushes),) * 2)
    counts = np.maximum(np.asarray(near.sum(axis=1)), 1)
    for _ in range(steps):
        around = np.asarray(near @ pushes) / counts * 0.92
        pushes = np.where(np.linalg.norm(around, axis=1, keepdims=True) > np.linalg.norm(pushes, axis=1, keepdims=True),
                          around, pushes)
    return pushes
