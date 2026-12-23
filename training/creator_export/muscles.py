"""Finds which muscle moves each vertex of the body, how much, and which way the skin slopes over it.

The muscles are those that clothes leave bare: of the upper arm, the forearm, the thigh, the calf and the neck. Each is a
swelling along a line between two joints, or two places, on one side of it. The application decides how much each
contracts.
"""

import numpy as np

from landmarks import smoothstep

STEEPEST = 60.0
"""The steepest slope that is kept, in shares of a muscle a metre."""

LIMBS = {
    "biceps": (("upperarm01", "upperarm02"), "lowerarm01", 1.0, (0.18, 0.60, 0.98)),
    "triceps": (("upperarm01", "upperarm02"), "lowerarm01", -1.0, (0.08, 0.45, 0.95)),
    "flexors": (("lowerarm01", "lowerarm02"), "wrist", 1.0, (-0.05, 0.25, 0.70)),
    "extensors": (("lowerarm01", "lowerarm02"), "wrist", -1.0, (-0.02, 0.25, 0.70)),
    "quadriceps": (("upperleg01", "upperleg02"), "lowerleg01", 1.0, (0.10, 0.60, 0.95)),
    "hamstrings": (("upperleg01", "upperleg02"), "lowerleg01", -1.0, (0.12, 0.50, 0.96)),
    "calf": (("lowerleg01", "lowerleg02"), "foot", -1.0, (-0.02, 0.26, 0.66)),
}
"""The joints of the limb a muscle lies on, the joint the limb ends at, whether it lies at the front or the back, and
where along the limb it starts, is thickest and ends."""

NECK = (np.array([0.062, 0.655, 0.018]), np.array([0.018, 0.520, 0.062]))
"""The neck's muscle on the left, from behind the ear to the breastbone."""
NECK_WIDTH = 0.0115


def muscle_names():
    return [f"{name}.{side}" for side in "LR" for name in (*LIMBS, "neck")]


def swelling(share, span):
    """0 before a muscle starts and after it ends, 1 where it is thickest, and smooth between."""
    start, thickest, end = span
    return smoothstep(start, thickest, share) * (1.0 - smoothstep(thickest, end, share))


def limb_share(surface, weights, names, places, side, limb):
    bones, last, front, span = limb
    start, end = places[names.index(f"{bones[0]}.{side}")], places[names.index(f"{last}.{side}")]
    along = end - start
    share = (surface - start) @ along / (along @ along)
    facing = np.array([0.0, 0.0, front]) - along * (along[2] * front / (along @ along))
    facing /= np.linalg.norm(facing)
    across = surface - start - share[:, None] * along
    across /= np.maximum(np.linalg.norm(across, axis=1, keepdims=True), 1e-6)
    mine = weights[:, [names.index(f"{bone}.{side}") for bone in bones]].sum(axis=1)
    return swelling(share, span) * smoothstep(-0.25, 0.95, across @ facing) * smoothstep(0.15, 0.7, mine)


def neck_share(surface, side):
    start, end = (place * [1.0 if side == "L" else -1.0, 1.0, 1.0] for place in NECK)
    along = end - start
    share = (surface - start) @ along / (along @ along)
    away = np.linalg.norm(surface - start - np.clip(share, 0.0, 1.0)[:, None] * along, axis=1)
    return swelling(share, (0.0, 0.6, 1.08)) * np.exp(-((away / NECK_WIDTH) ** 2))


def slopes(surface, normals, faces, share):
    """The gradient of `share` over the surface at each vertex."""
    a, b, c = (surface[faces[:, k]] for k in range(3))
    facing = np.cross(b - a, c - a)
    area = np.maximum((facing**2).sum(axis=1, keepdims=True), 1e-18)
    rises = share[faces]
    slope = (np.cross(facing, c - b) * rises[:, :1] + np.cross(facing, a - c) * rises[:, 1:2]
             + np.cross(facing, b - a) * rises[:, 2:3]) / area
    size = np.sqrt(area)
    total = np.stack([np.bincount(faces.ravel(), np.repeat(slope[:, k] * size[:, 0], 3), len(surface))
                      for k in range(3)], axis=1)
    total /= np.maximum(np.bincount(faces.ravel(), np.repeat(size[:, 0], 3), len(surface)), 1e-18)[:, None]
    return total - normals * (total * normals).sum(axis=1, keepdims=True)


def tangent_frames(surface, normals, sources, uvs, triangles):
    """The same tangents and bitangents as `RefinedSurface::tangents` works out."""
    corners = surface[sources[triangles]]
    first, second = corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0]
    first_uv, second_uv = (uvs[triangles[:, k]] - uvs[triangles[:, 0]] for k in (1, 2))
    sign = np.where(first_uv[:, 0] * second_uv[:, 1] - second_uv[:, 0] * first_uv[:, 1] < 0, -1.0, 1.0)[:, None]
    along = (first * second_uv[:, 1:] - second * first_uv[:, 1:]) * sign
    across = (second * first_uv[:, :1] - first * second_uv[:, :1]) * sign
    spread = lambda values: np.stack([np.bincount(triangles.ravel(), np.repeat(values[:, k], 3), len(sources))
                                      for k in range(3)], axis=1)
    along, across, up = spread(along), spread(across), normals[sources]
    tangent = along - up * (up * along).sum(axis=1, keepdims=True)
    tangent /= np.maximum(np.linalg.norm(tangent, axis=1, keepdims=True), 1e-12)
    bitangent = np.cross(up, tangent)
    return tangent, bitangent * np.where((bitangent * across).sum(axis=1) < 0, -1.0, 1.0)[:, None]


def render_muscles(surface, normals, faces, weights, names, places, sources, uvs, triangles):
    """Two 16-bit numbers per render vertex: its muscle in the upper 5 bits and how much it follows it in the lower 11,
    then how steeply that rises along the tangent and the bitangent, 128 for not at all and 1 for `STEEPEST` / 127."""
    shares = [limb_share(surface, weights, names, places, side, limb) if limb else neck_share(surface, side)
              for side in "LR" for limb in (*LIMBS.values(), None)]
    shares = np.stack(shares, axis=1)
    order = np.argsort(-shares, axis=1)
    most = np.take_along_axis(shares, order[:, :2], axis=1)
    share = most[:, 0] - most[:, 1]
    slope = slopes(surface, normals, faces, share)[sources]
    tangent, bitangent = tangent_frames(surface, normals, sources, uvs, triangles)
    kept = [np.clip(np.round((slope * way).sum(axis=1) / STEEPEST * 127), -127, 127).astype(int) + 128
            for way in (tangent, bitangent)]
    print(f"muscles: {np.count_nonzero(share > 0.02)} vertices, steepest slope {np.linalg.norm(slope, axis=1).max():.0f}/m")
    return np.stack([order[sources, 0] << 11 | np.round(share[sources] * 2047).astype(int), kept[0] << 8 | kept[1]],
                    axis=1).astype(np.uint16)
