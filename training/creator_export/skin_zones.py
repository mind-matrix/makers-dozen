"""Paints what the skin is like where: `skin_zones.png` and `face_zones.png`, `skin_finish.png` and `face_finish.png`.

The zones hold how large the pores are (red), how readily the skin crinkles as it ages (green), how red the blood in it
makes it, 128 being usual, less being darker and bluer (blue), and how much sun it sees over the years (alpha).

The finish of the head holds the slopes of a scanned face (red, green), where lips are, from 128 on, and nails and the
moist edges of the lids, below (blue), and how matt the skin is (alpha). That of the body has no slopes, because the
scan shows a head only.
"""

import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter, map_coordinates
from scipy.spatial import cKDTree

from export_skins import rasterize
from landmarks import smoothstep

ZONES_SIZE = 512
FACE_FINISH_SIZE = 1024
BODY_FINISH_SIZE = 512
RELIEF_SLOPE = 0.0022
LID_EDGE = 0.0008
"""How far the edges of the lids are moist, in metres."""
SCAN_BAND = (1.1, 9.0)
"""The size of the folds that are taken from the scan: from and up to, in texels of 2048."""

FACE_ZONES = (
    ((0.000, 0.700, 0.158), 0.016, 1.00, 0.10, 0.80, 1.00),
    ((0.000, 0.722, 0.146), 0.014, 0.75, 0.15, 0.62, 1.00),
    ((0.014, 0.694, 0.143), 0.010, 1.00, 0.10, 0.84, 0.95),
    ((0.026, 0.700, 0.130), 0.013, 0.95, 0.35, 0.68, 0.95),
    ((0.044, 0.700, 0.115), 0.018, 0.66, 0.55, 0.70, 1.00),
    ((0.058, 0.685, 0.080), 0.022, 0.36, 0.62, 0.55, 0.90),
    ((0.000, 0.765, 0.142), 0.022, 0.62, 0.40, 0.54, 0.95),
    ((0.032, 0.775, 0.128), 0.024, 0.45, 0.45, 0.50, 1.00),
    ((0.060, 0.755, 0.080), 0.022, 0.30, 0.55, 0.45, 1.00),
    ((0.000, 0.632, 0.138), 0.017, 0.72, 0.45, 0.62, 0.45),
    ((0.022, 0.640, 0.128), 0.014, 0.50, 0.65, 0.50, 0.42),
    ((0.000, 0.681, 0.150), 0.009, 0.50, 0.70, 0.58, 0.45),
    ((0.031, 0.7170, 0.133), 0.0085, 0.05, 1.00, 0.36, 0.80),
    ((0.021, 0.7215, 0.131), 0.0065, 0.05, 0.90, 0.28, 0.70),
    ((0.031, 0.7385, 0.135), 0.0080, 0.03, 0.90, 0.52, 0.80),
    ((0.046, 0.7280, 0.122), 0.0070, 0.08, 1.00, 0.55, 0.95),
    ((0.076, 0.720, 0.030), 0.030, 0.20, 0.35, 0.72, 0.95),
    ((0.045, 0.635, 0.085), 0.022, 0.40, 0.70, 0.50, 0.50),
)
"""The middle of a place on the left half of the face, how far it reaches, then its pores, crinkles, blood and sun. In
the metres of the template, which is 1.66 m tall."""
ELSEWHERE_ON_HEAD = (0.24, 0.62, 0.50, 0.80)


def spread(points, spots):
    """The values of `spots` at `points`, each strongest where it is, and `ELSEWHERE_ON_HEAD` away from all of them."""
    x, y, z = np.abs(points[:, 0]), points[:, 1], points[:, 2]
    total = np.full(len(points), 0.10)
    values = np.outer(total, ELSEWHERE_ON_HEAD)
    for (cx, cy, cz), reach, *amounts in spots:
        share = np.exp(-((x - cx) ** 2 + (y - cy) ** 2 + (z - cz) ** 2) / (reach * reach))
        values += np.outer(share, amounts)
        total += share
    return values / total[:, None]


def limb_values(points, normals, weights, names, joints):
    """The zones of the skin below the head of the body whose vertices are `points`."""

    def of(*starts):
        """How much of each point follows the joints whose names start so."""
        joined = [k for k, name in enumerate(names[: weights.shape[1]]) if name.startswith(starts)]
        return weights[:, joined].sum(axis=1)

    x, y, z = points.T
    side = np.sign(x)
    arm, hand = of("upperarm", "lowerarm", "wrist", "finger", "metacarpal"), of("wrist", "finger", "metacarpal")
    forearm, leg = of("lowerarm"), of("upperleg", "lowerleg", "foot", "toe")
    calf, foot = of("lowerleg"), of("foot", "toe")
    back_of_trunk = smoothstep(0.02, -0.04, z - joints["spine03"][2])
    top = smoothstep(1.28, 1.44, y) * (1.0 - arm)

    def facing(names_of, direction):
        """How far skin faces `direction`, given for the left, from 0 to 1."""
        way = np.array(direction) / np.linalg.norm(direction)
        return smoothstep(-0.35, 0.65, normals @ (way * [0.0, 1.0, 1.0]) + normals[:, 0] * side * way[0]) * names_of

    outer_arm = facing(arm, (0.55, 0.70, -0.25))
    inner_arm = 1.0 - outer_arm
    along = joints["finger3-1.L"] - joints["wrist.L"]
    across = joints["finger5-1.L"] - joints["finger2-1.L"]
    back = np.cross(along, across)
    back *= np.sign(back @ [0.6, 0.8, 0.0])
    on_back = facing(1.0, back)
    trunk = np.clip(1.0 - arm - leg, 0.0, 1.0)

    def mix(low, high, share):
        return low + (high - low) * share

    pores = 0.20 * trunk + 0.18 * leg + arm * 0.20 + 0.16 * top + 0.16 * back_of_trunk * trunk
    pores = mix(pores, 0.05, hand * (1.0 - on_back))
    pores = mix(pores, 0.04, foot * smoothstep(0.2, -0.5, normals[:, 1]))
    belly = smoothstep(1.20, 1.05, y) * trunk * (1.0 - back_of_trunk)
    crinkles = trunk * mix(0.30, 0.22, back_of_trunk) + 0.55 * belly + 0.40 * top * (1.0 - back_of_trunk)
    crinkles += (arm - hand) * mix(0.62, 1.00, inner_arm) + hand * mix(0.10, 1.00, on_back)
    crinkles += leg * 0.50 + calf * 0.15
    knee = np.exp(-(((y - joints["lowerleg01.L"][1]) / 0.075) ** 2)) * leg
    crinkles = np.clip(crinkles + 0.45 * knee, 0.0, 1.0) * (1.0 - 0.85 * foot * smoothstep(0.2, -0.5, normals[:, 1]))

    blood = np.full(len(points), 0.50) + 0.07 * top * (1.0 - back_of_trunk)
    blood -= 0.05 * inner_arm * (arm - hand)
    for joint, reach, amount in (("lowerarm01", 0.045, 0.17), ("lowerleg01", 0.060, 0.12)):
        for end, sign in (("L", 1.0), ("R", -1.0)):
            near = np.exp(-((np.linalg.norm(points - joints[f"{joint}.{end}"], axis=1) / reach) ** 4))
            faces_out = smoothstep(-0.2, 0.7, normals[:, 2] * (1.0 if joint == "lowerleg01" else -1.0))
            blood += amount * near * faces_out
    for end in "LR":
        for finger in range(1, 6):
            for bone, amount in ((1, 0.13), (2, 0.18), (3, 0.13)):
                away = np.linalg.norm(points - joints[f"finger{finger}-{bone}.{end}"], axis=1)
                blood += amount * np.exp(-((away / 0.012) ** 2)) * on_back
            tip = joints[f"finger{finger}-3.{end}"] * 1.9 - joints[f"finger{finger}-2.{end}"] * 0.9
            blood += 0.20 * np.exp(-((np.linalg.norm(points - tip, axis=1) / 0.012) ** 2))
    blood += 0.16 * hand * (1.0 - on_back) + 0.12 * foot
    sun = 0.10 * trunk + 0.75 * top + 0.35 * back_of_trunk * trunk * smoothstep(1.1, 1.35, y)
    sun += (
        (arm - hand - forearm) * mix(0.10, 0.70, outer_arm)
        + forearm * mix(0.15, 0.95, outer_arm)
        + hand * mix(0.0, 1.0, on_back)
    )
    sun += leg * 0.12 + calf * 0.40 * (1.0 - foot)
    return np.stack([pores, crinkles, blood, sun], axis=1)


def crinkle_rows(points, normals, weights, names, joints, frames, sources):
    """How far crinkles run along the rows of the texture at each vertex of the texture: they lie around the limbs."""
    axes = np.zeros((len(points), 3))
    ends = {"upperarm": "lowerarm01", "lowerarm": "wrist", "upperleg": "lowerleg01", "lowerleg": "foot"}
    for k, name in enumerate(names[: weights.shape[1]]):
        part, _, end = name.partition(".")
        stem = part[:8] if part.startswith(("upperarm", "lowerarm", "upperleg", "lowerleg")) else None
        if stem is not None:
            way = joints[f"{ends[stem]}.{end}"] - joints[f"{stem}01.{end}"]
        elif part.startswith(("finger", "wrist", "metacarpal")):
            way = joints[f"finger3-1.{end}"] - joints[f"wrist.{end}"]
        else:
            way = np.array([0.0, 1.0, 0.0])
        axes += np.outer(weights[:, k], way / np.linalg.norm(way))
    axes = axes[sources]
    tangent, bitangent = frames
    along_rows, along_columns = (np.einsum("ij,ij->i", axes, way) ** 2 for way in (tangent, bitangent))
    return along_columns / np.maximum(along_rows + along_columns, 1e-9)


def scanned_slopes(relief, texels):
    """The slopes of the folds of the scanned face in the head's texture, whose places in the body's are `texels`."""
    relief = np.where(np.abs(relief) < 40.0, 0.0, relief)
    relief = gaussian_filter(relief, SCAN_BAND[0]) - gaussian_filter(relief, SCAN_BAND[1])
    down, across = np.gradient(relief * RELIEF_SLOPE)
    at = [texels[..., 1] * relief.shape[0] - 0.5, texels[..., 0] * relief.shape[1] - 0.5]
    return [map_coordinates(slope, at, order=1, mode="nearest") for slope in (across, down)]


def in_bytes(value):
    return np.uint8(np.round(np.clip(value, 0.0, 1.0) * 255.0))


def filled(values, covered):
    """`values` of the texels that are covered, spread over the others around them."""
    share = covered.astype(np.float64)
    result, reached = np.where(covered[..., None], values, 0.0), share
    for sigma in (1.5, 4.0, 12.0):
        soft = np.stack(
            [gaussian_filter(np.where(covered, values[..., k], 0.0), sigma) for k in range(values.shape[2])], axis=-1
        )
        weight = gaussian_filter(share, sigma)
        new = (reached < 0.5) & (weight > 1e-3)
        result[new] = soft[new] / weight[new][:, None]
        reached = np.where(new, 1.0, reached)
    return result


def matt(places):
    """How matt the skin is at `places` of the template."""
    x, y, z = np.abs(places[..., 0]), places[..., 1], places[..., 2]

    def blob(cx, cy, cz, r):
        return np.exp(-(((x - cx) ** 2 + (y - cy) ** 2 + (z - cz) ** 2) / (r * r)))

    oily = np.maximum.reduce(
        [
            0.85 * blob(0.0, 0.775, 0.142, 0.032),
            1.0 * blob(0.0, 0.700, 0.160, 0.020),
            0.75 * blob(0.0, 0.725, 0.150, 0.016),
            0.6 * blob(0.0, 0.632, 0.142, 0.016),
            0.5 * blob(0.045, 0.712, 0.118, 0.018),
            0.7 * blob(0.031, 0.738, 0.135, 0.009),
        ]
    )
    on_head = smoothstep(0.55, 0.61, y)
    return 0.78 - 0.16 * on_head - 0.30 * oily * on_head


def paint_zones(points, plain, normals, weights, names, joints, sources, uvs, windows, relief, regions, lids):
    """The zones and the finish for each of `windows`, the head's last. `points` are the vertices of the body with
    `joints`, `plain` those of the template, `relief` the height of a scanned face and `regions` where lips (red) and
    nails (green) are, both in the body's texture. `lids` are lines of vertices along the edges of the lids."""
    head = smoothstep(0.590, 0.640, plain[:, 1]) * (np.abs(plain[:, 0]) < 0.11)
    values = limb_values(points, normals, weights, names, joints)
    values += (spread(plain, FACE_ZONES) - values) * head[:, None]
    vertices = np.column_stack([values[sources], plain[sources], uvs])
    images = {}
    for window in windows:
        drawn, covered = rasterize(window.uvs, window.triangles, vertices.astype(np.float32), ZONES_SIZE)
        zones = filled(drawn[..., :4], covered > 0)
        images[f"{window.name}_zones"] = in_bytes(zones)
        size = FACE_FINISH_SIZE if window.name == "face" else BODY_FINISH_SIZE
        drawn, covered = rasterize(window.uvs, window.triangles, vertices[:, 4:].astype(np.float32), size)
        drawn = filled(drawn, covered > 0)
        at = [drawn[..., 4] * regions.shape[0] - 0.5, drawn[..., 3] * regions.shape[1] - 0.5]
        lips, nails = (
            map_coordinates(regions[..., k].astype(np.float64), at, order=1, mode="nearest") / 255.0 for k in (0, 1)
        )
        marks = np.maximum(gaussian_filter(lips, 1.0), nails * 0.5)
        if window.name == "face":
            marks = np.maximum(marks, 0.5 * lid_edges(drawn[..., :3], [plain[line] for line in lids]))
            first, second = (slope * 0.5 + 127.0 / 255.0 for slope in scanned_slopes(relief, drawn[..., 3:5]))
        else:
            first = second = np.full(drawn.shape[:2], 127.0 / 255.0)
        images[f"{window.name}_finish"] = in_bytes(np.stack([first, second, marks, matt(drawn[..., :3])], axis=-1))
    return images


def lid_edges(places, lines):
    """How far `places` of the template belong to the edges of the lids that `lines` run along."""
    dense = [
        line[:-1] + (line[1:] - line[:-1]) * share
        for line in lines
        for share in np.linspace(0.0, 1.0, 9)[:, None, None]
    ]
    away = cKDTree(np.concatenate(dense)).query(places.reshape(-1, 3), distance_upper_bound=0.01)[0]
    return np.exp(-((np.minimum(away, 1.0) / LID_EDGE) ** 2)).reshape(places.shape[:2])


def write_zones(images, folder):
    for name, image in images.items():
        Image.fromarray(image, "RGBA").save(folder / f"{name}.png", optimize=True)
