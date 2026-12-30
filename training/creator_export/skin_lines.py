"""Draws lines on the skin into textures that stay sharp when they are drawn larger than they are.

A texel holds the way to the middle of the closest line along the tangent and the bitangent (red, green), the number of
that line, 0 for none (blue), and how strong the line is there as a share of its strongest (alpha). What a line looks
like is up to whoever draws it: a vein, a crease or a tendon.
"""

import numpy as np
from scipy.interpolate import CubicSpline
from scipy.ndimage import gaussian_filter1d
from scipy.spatial import cKDTree

from export_skins import rasterize
from landmarks import smoothstep
from relief import tangent_frames
from skin_places import scales

SPACING = 0.001
"""How far apart the points along a line are, in metres."""
HELD_TEXELS = 2.6
"""How many texels to either side of a line a texture holds the way to it at least."""
COLUMNS = 9
"""What a point of a line has: its place, which way the line runs, its width, its strength and its number."""


def wandering(line, chance, meander, spacing=SPACING):
    """`line` in even steps, wandering off to either side by `meander`: how far, and over which length. Also which way
    it runs at each of them."""
    steps = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))])
    fine = np.linspace(0.0, steps[-1], max(int(steps[-1] / spacing), 4))
    places = CubicSpline(steps, line)(fine)
    ways = np.gradient(places, axis=0)
    ways /= np.maximum(np.linalg.norm(ways, axis=1, keepdims=True), 1e-9)
    amount, length = meander
    noise = gaussian_filter1d(chance.normal(size=len(fine) + 400), length / spacing / 2.0)[200:-200]
    ends = min(0.02, steps[-1] * 0.4)
    noise *= amount / max(noise.std(), 1e-9) * smoothstep(0.0, ends, np.minimum(fine, steps[-1] - fine))
    across = np.stack([-ways[:, 1], ways[:, 0]], axis=1)
    return places + across * np.clip(noise, -1.8 * amount, 1.8 * amount)[:, None], ways


def line_points(points, width, strength, number):
    """The points of a line that runs through `points` of the skin in their order."""
    ways = np.gradient(gaussian_filter1d(points, 2.0, axis=0, mode="nearest"), axis=0)
    ways /= np.maximum(np.linalg.norm(ways, axis=1, keepdims=True), 1e-9)
    same = np.ones(len(points))
    return np.column_stack([points, ways, same * width, same * strength, same * number])


def level_points(points, faces, field, width, strength, number, spacing=SPACING):
    """The points of the line on the skin where `field`, a value of each vertex, is 0. `strength` is one too."""
    values, corners, strengths = field[faces], points[faces], strength[faces]
    cut = (values.min(axis=1) < 0.0) & (values.max(axis=1) >= 0.0) & (strengths.max(axis=1) > 0.0)
    values, corners, strengths = values[cut], corners[cut], strengths[cut]
    ends, shares = [], []
    for first, second in ((0, 1), (1, 2), (2, 0)):
        low, high = values[:, first], values[:, second]
        crossed = (low < 0.0) != (high < 0.0)
        at = np.where(crossed, low / np.where(crossed, low - high, 1.0), np.nan)[:, None]
        ends.append(corners[:, first] + (corners[:, second] - corners[:, first]) * at)
        shares.append(strengths[:, first] + (strengths[:, second] - strengths[:, first]) * at[:, 0])
    ends, shares = np.stack(ends, axis=1), np.stack(shares, axis=1)
    order = np.argsort(np.isnan(shares), axis=1, kind="stable")[:, :2]
    pick = np.arange(len(ends))[:, None]
    ends, shares = ends[pick, order], shares[pick, order]
    ways = ends[:, 1] - ends[:, 0]
    lengths = np.linalg.norm(ways, axis=1)
    counts = np.maximum(np.ceil(lengths / spacing).astype(int), 1)
    of = np.repeat(np.arange(len(ends)), counts)
    part = (np.concatenate([np.arange(count) for count in counts]) + 0.5) / counts[of] if len(ends) else np.empty(0)
    same = np.ones(len(of))
    return np.column_stack(
        [
            ends[of, 0] + ways[of] * part[:, None],
            ways[of] / np.maximum(lengths[of], 1e-9)[:, None],
            same * width,
            np.clip(shares[of, 0] + (shares[of, 1] - shares[of, 0]) * part, 0.0, 1.0),
            same * number,
        ]
    )


class SkinOnTexture:
    """Where the texture `window` of `size` texels shows the skin of the body at `points`, in metres, whose vertices
    are at `uvs` of the body's texture."""

    def __init__(self, points, normals, sources, uvs, triangles, window, size):
        tangent, bitangent = tangent_frames(points, normals, sources, uvs, triangles)
        skin = points[sources]
        texel = scales(skin, window.uvs, window.triangles) / size
        drawn, covered = rasterize(
            window.uvs, window.triangles, np.column_stack([skin, tangent, bitangent, texel]), size
        )
        self.size = size
        self.texels = covered > 0
        found = drawn[self.texels]
        self.points = found[:, :3]
        self.texel = found[:, 9]
        ways = found[:, 3:9].reshape(-1, 2, 3)
        self.ways = ways / np.maximum(np.linalg.norm(ways, axis=2, keepdims=True), 1e-9)

    def paint(self, lines, reach, held):
        """The texture of `lines`, the points of all of them. The way to a line is held over `reach` metres, as far as
        `held` widths from it, and at least over `HELD_TEXELS`."""
        away, near = cKDTree(lines[:, :3]).query(self.points, k=24, distance_upper_bound=2.0 * reach)
        known = near < len(lines)
        line = lines[np.where(known, near, 0)]
        way = line[..., :3] - self.points[:, None]
        along = (way * line[..., 3:6]).sum(axis=2, keepdims=True)
        way -= line[..., 3:6] * np.clip(along, -SPACING, SPACING)
        flat = np.einsum("tkc,tac->tka", way, self.ways)
        distance = np.linalg.norm(flat, axis=2) / np.maximum(line[..., 6] * line[..., 7], 1e-6)
        distance = np.where(known, distance, np.inf)
        best = np.arange(len(self.points)), np.argmin(distance, axis=1)
        close = np.linalg.norm(flat[best], axis=1) < HELD_TEXELS * self.texel
        shown = np.isfinite(distance[best]) & (close | (distance[best] < held))
        image = np.zeros((self.size, self.size, 4), dtype=np.uint8)
        image[..., :2] = 127
        across = np.round(np.clip(flat[best] / reach * 0.5 + 0.5, 0.0, 1.0) * 254.0)
        numbered = np.column_stack([across, line[best][:, 8], np.round(line[best][:, 7] * 255.0)])
        image[self.texels] = np.where(shown[:, None], numbered, [127, 127, 0, 0])
        return image, shown.mean()
