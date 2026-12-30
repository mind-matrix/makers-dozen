"""Places the follicles that scalp hair, brows, lashes, beards and body hair grow from.

A follicle is a place in a surface triangle (two of its three barycentric weights), a growth direction in the
triangle's frame (its first edge, its normal and their cross product), a threshold and a relative length. What the
threshold means depends on the group: for `scalp` the recession at which the hair is lost, for `beard` the part of
the beard it belongs to (`BEARD_PARTS`), for `body` the growth at which it appears. Scalp and beard follicles are
ordered so that any prefix covers the whole area evenly; body follicles are ordered by threshold.
"""

import numpy as np
from PIL import Image

FOLLICLE_GROUPS = ("scalp", "brow", "lash", "beard", "body")
BEARD_PARTS = {"moustache": 0.1, "patch": 0.2, "chin": 0.3, "jaw": 0.4, "sideburn": 0.5, "cheek": 0.6, "neck": 0.7}
BEARD_LENGTHENS = (0.060, 0.122)
COUNTS = {"scalp": 15000, "brow": 2 * 520, "beard": 7000, "body": 9000}
HAIR_TEXTURE = "old_darkskinned_female_diffuse.png"
HAIR_DARKNESS = 26.0
ENCLOSED = 0.3
BROW_LINE = np.array([[0.0115, 0.7472], [0.022, 0.7490], [0.034, 0.7511], [0.044, 0.7509], [0.0555, 0.7466]])
BROW_HALF_WIDTH = np.array([0.0030, 0.0037, 0.0034, 0.0026, 0.0010])
CROWN = np.array([0.004, 0.838, 0.012])


def smoothstep(low, high, value):
    t = np.clip((value - low) / (high - low), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def unit(vectors):
    return vectors / np.maximum(np.linalg.norm(vectors, axis=-1, keepdims=True), 1e-12)


class Candidates:
    """Random points on the surface, spread evenly by area."""

    def __init__(self, surface, normals, faces, uvs, render_faces, keep, count, generator):
        chosen = np.nonzero(keep)[0]
        corners = surface[faces[chosen]]
        area = np.linalg.norm(np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0]), axis=1)
        picks = chosen[generator.choice(len(chosen), count, p=area / area.sum())]
        first = np.sqrt(generator.random(count))
        second = generator.random(count)
        self.weights = np.stack([1 - first, first * (1 - second), first * second], axis=1)
        self.triangles = picks
        self.vertices = faces[picks]
        blend = lambda values, index: (values[index] * self.weights[:, :, None]).sum(axis=1)
        self.points = blend(surface, self.vertices)
        self.normals = unit(blend(normals, self.vertices))
        self.uvs = blend(uvs, render_faces[picks])

    def subset(self, index):
        result = object.__new__(Candidates)
        for name, values in self.__dict__.items():
            setattr(result, name, values[index])
        return result


def spread_order(points, count):
    """Indices of `count` points, each the farthest from those before it."""
    order = np.empty(count, dtype=np.int64)
    distance = np.full(len(points), np.inf)
    current = 0
    for index in range(count):
        order[index] = current
        distance = np.minimum(distance, ((points - points[current]) ** 2).sum(axis=1))
        current = int(np.argmax(distance))
    return order


def follicle_group(surface, picked, directions, threshold, length):
    corners = surface[picked.vertices]
    along = unit(corners[:, 1] - corners[:, 0])
    normal = unit(np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0]))
    across = np.cross(normal, along)
    directions = unit(directions)
    local = np.stack([(directions * axis).sum(axis=1) for axis in (along, normal, across)], axis=1)
    return {
        "vertices": picked.vertices,
        "places": picked.weights[:, 1:],
        "directions": local,
        "threshold": np.clip(threshold, 0.0, 1.0),
        "length": np.clip(length, 0.0, 1.0),
    }


def sample_image(image, uvs):
    height, width = image.shape[:2]
    x = np.clip((uvs[:, 0] * width).astype(int), 0, width - 1)
    y = np.clip((uvs[:, 1] * height).astype(int), 0, height - 1)
    return image[y, x]


def scalp_mask(skins):
    """Where MakeHuman paints hair on the scalp, as an image in [0, 1]."""
    from scipy.ndimage import gaussian_filter

    image = np.asarray(Image.open(skins / HAIR_TEXTURE).convert("RGB")).astype(np.float64).mean(axis=2)
    dark = (gaussian_filter(image, 5.0) < HAIR_DARKNESS).astype(np.float64)
    dark[:, : int(0.62 * dark.shape[1])] = 0.0
    dark = np.maximum(dark, dark[::-1][_mirror_rows(dark.shape[0])])
    return gaussian_filter(dark, 4.0)


def _mirror_rows(height):
    centre = 0.5168 * height
    rows = np.clip((height - 1) - (2 * centre - np.arange(height)), 0, height - 1)
    return rows.astype(int)


def grow_follicles(skins, surface, normals, faces, uvs, render_faces, landmarks, stencils, occlusion):
    generator = np.random.default_rng(11)
    centres = surface[faces].mean(axis=1)
    arguments = (surface, normals, faces, uvs, render_faces)
    skin = (stencils @ landmarks.is_skin.astype(np.float64))[faces].min(axis=1) > 0.99
    skin &= occlusion[faces].min(axis=1) > ENCLOSED
    return {
        "scalp": _scalp(skins, arguments, centres, skin, generator),
        "brow": _brows(arguments, centres, skin, generator),
        "lash": _lashes(surface, faces, landmarks, generator),
        "beard": _beard(arguments, centres, skin, generator),
        "body": _body(arguments, centres, skin, generator),
    }


def _scalp(skins, arguments, centres, skin, generator):
    mask = scalp_mask(skins)
    head = skin & (centres[:, 1] > 0.63)
    cloud = Candidates(*arguments, head, 160000, generator)
    ears = (np.abs(cloud.points[:, 0]) > 0.0735) & (cloud.points[:, 1] < 0.752) & (cloud.points[:, 2] > 0.028)
    inside = (sample_image(mask, cloud.uvs) > 0.5) & ~ears
    inside &= cloud.points[:, 1] > 0.640 + 0.25 * np.maximum(cloud.points[:, 2], 0.0)
    inside &= (cloud.points[:, 1] > 0.768) | (cloud.points[:, 2] < 0.075)
    cloud = cloud.subset(np.nonzero(inside)[0])
    cloud = cloud.subset(spread_order(cloud.points, COUNTS["scalp"]))
    away = cloud.points - CROWN
    away -= (away * cloud.normals).sum(axis=1, keepdims=True) * cloud.normals
    directions = cloud.normals + 0.6 * unit(away)
    x, y, z = np.abs(cloud.points[:, 0]), cloud.points[:, 1], cloud.points[:, 2]
    top = np.maximum(smoothstep(0.775, 0.815, y), smoothstep(0.070, 0.084, z))
    front = np.clip((0.135 - z) / 0.16, 0.0, 1.0)
    temple = np.exp(-(((x - 0.048) / 0.018) ** 2) - ((z - 0.105) / 0.022) ** 2)
    crown = np.exp(-((x / 0.034) ** 2) - ((z - 0.0) / 0.036) ** 2)
    keeps = 0.35 + 0.55 * front - 0.32 * temple - 0.35 * crown
    threshold = np.where(top > 0, (1 - top) + top * keeps, 1.0) + generator.normal(0, 0.03, len(x)).clip(-0.06, 0.06)
    return follicle_group(arguments[0], cloud, directions, threshold, 1.0 - 0.25 * generator.random(len(x)) ** 2)


def _brows(arguments, centres, skin, generator):
    region = skin & (np.abs(centres[:, 1] - 0.75) < 0.011) & (centres[:, 2] > 0.09) & (np.abs(centres[:, 0]) < 0.062)
    cloud = Candidates(*arguments, region, 60000, generator)
    x, y = np.abs(cloud.points[:, 0]), cloud.points[:, 1]
    line = np.interp(x, BROW_LINE[:, 0], BROW_LINE[:, 1])
    half = np.interp(x, BROW_LINE[:, 0], BROW_HALF_WIDTH)
    across = (y - line) / half
    density = np.clip(1.25 - across**2, 0.0, 1.0) * smoothstep(0.0095, 0.0185, x) * (1 - smoothstep(0.050, 0.0565, x))
    keep = np.nonzero(generator.random(len(x)) < density)[0]
    cloud, across = cloud.subset(keep), across[keep]
    order = spread_order(cloud.points, COUNTS["brow"])
    cloud, across = cloud.subset(order), across[order]
    x, side = np.abs(cloud.points[:, 0]), np.sign(cloud.points[:, 0])
    along = smoothstep(0.011, 0.028, x)
    tail = smoothstep(0.036, 0.055, x)
    rise = (1 - along) * 0.75 + along * (0.35 - 0.75 * across.clip(-1, 1) * 0.6) - tail * 0.65
    directions = np.stack([side * (0.35 + 0.75 * along), rise, np.zeros(len(x))], axis=1)
    directions = unit(directions + generator.normal(0, 0.09, directions.shape)) + cloud.normals * 0.30
    length = (0.75 + 0.25 * along - 0.35 * tail) * (1 - 0.3 * generator.random(len(x)))
    return follicle_group(arguments[0], cloud, directions, np.zeros(len(x)), length)


def _lashes(surface, faces, landmarks, generator):
    groups = []
    for side in range(2):
        eye = landmarks.eyes[side]
        for line, count, up in zip(landmarks.margins[side], (120, 44), (1.0, -1.0)):
            line = np.asarray(line)
            line = _lid_edge(surface, faces, line[np.argsort(surface[line, 0])])
            points = surface[line]
            reach = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(points, axis=0), axis=1))])
            places = (np.linspace(0.07, 0.97, count) + generator.normal(0, 0.002, count)).clip(0, 0.999) * reach[-1]
            segment = np.clip(np.searchsorted(reach, places, side="right") - 1, 0, len(line) - 2)
            blend = (places - reach[segment]) / (reach[segment + 1] - reach[segment])
            root = points[segment] * (1 - blend[:, None]) + points[segment + 1] * blend[:, None]
            offset = root - eye
            fan = np.stack([offset[:, 0] * 28.0, np.full(count, 0.35 * up), np.full(count, 1.0)], axis=1)
            fan += generator.normal(0, 0.06, fan.shape)
            outward = np.sign(eye[0]) * offset[:, 0] / 0.013
            length = (0.72 + 0.28 * outward.clip(-1, 1)) * (1.0 if up > 0 else 0.45)
            length *= 1 - 0.25 * generator.random(count)
            third = _on_lid(surface, faces, line, up)[segment]
            groups.append((np.stack([line[segment], line[segment + 1], third], axis=1), blend, fan, length, up))
    vertices = np.concatenate([group[0] for group in groups])
    corners = surface[vertices]
    along = unit(corners[:, 1] - corners[:, 0])
    normal = unit(np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0]))
    fans = unit(np.concatenate([group[2] for group in groups]))
    blend = np.concatenate([group[1] for group in groups])
    return {
        "vertices": vertices,
        "places": np.stack([blend, np.zeros(len(blend))], axis=1),
        "directions": np.stack(
            [(fans * axis).sum(axis=1) for axis in (along, normal, np.cross(normal, along))], axis=1
        ),
        "threshold": np.concatenate([np.full(len(group[1]), 0.0 if group[4] > 0 else 1.0) for group in groups]),
        "length": np.concatenate([group[3] for group in groups]),
    }


def _lid_edge(surface, faces, line):
    """`line` of vertices along the edge of a lid with the points that lie on `surface` between each two of them."""
    around = {vertex: set(faces[(faces == vertex).any(axis=1)].ravel()) - set(line) for vertex in line}
    edge = [line[0]]
    for before, after in zip(line[:-1], line[1:]):
        shared = np.array(sorted(around[before] & around[after]))
        middle = (surface[before] + surface[after]) * 0.5
        edge += [shared[np.argmin(np.linalg.norm(surface[shared] - middle, axis=1))], after]
    return np.array(edge)


def _on_lid(surface, faces, line, up):
    """For each two vertices next to each other on `line`, the third of the triangle that they have on the outside of
    the lid, which the skin rises to when `up` is 1 and falls to when it is -1."""
    thirds = []
    for first, second in zip(line[:-1], line[1:]):
        triangles = faces[(faces == first).any(axis=1) & (faces == second).any(axis=1)]
        others = triangles[(triangles != first) & (triangles != second)]
        spokes = surface[others] - (surface[first] + surface[second]) * 0.5
        thirds.append(others[np.argmax(spokes[:, 1] * up / np.linalg.norm(spokes, axis=1))])
    return np.array(thirds)


def _beard(arguments, centres, skin, generator):
    region = skin & (centres[:, 1] > 0.585) & (centres[:, 1] < 0.745) & (centres[:, 2] > 0.045)
    cloud = Candidates(*arguments, region, 90000, generator)
    x, y, z = np.abs(cloud.points[:, 0]), cloud.points[:, 1], cloud.points[:, 2]
    outside = ~((y > 0.640) & (z < 0.112) & (x < 0.03))
    lip = ((x / 0.0275) ** 2 + ((y - 0.6605) / np.where(y > 0.6605, 0.0098, 0.0125)) ** 2) < 1.0
    parts = np.full(len(x), "", dtype=object)
    cheek_line = np.interp(x, [0.0, 0.026, 0.040, 0.055, 0.066, 0.080], [0.676, 0.674, 0.668, 0.679, 0.700, 0.742])
    neck_line = np.interp(z, [0.045, 0.06, 0.08, 0.10, 0.13], [0.700, 0.672, 0.645, 0.614, 0.603])
    moustache = (x < 0.030) & (y > 0.6605) & (y < 0.6815 - 0.18 * x) & (z > 0.115)
    parts[(y < cheek_line) & (y > neck_line)] = "jaw"
    parts[(parts == "jaw") & (x > 0.058) & (y > 0.690)] = "sideburn"
    parts[(parts == "jaw") & (x > 0.032) & (x < 0.060) & (y > 0.655)] = "cheek"
    parts[(parts == "jaw") & (x < 0.030) & (y < 0.652)] = "chin"
    parts[(parts == "jaw") & (x < 0.034) & (x > 0.026) & (y > 0.64)] = "moustache"
    parts[(x < 0.009) & (y < 0.6495) & (y > 0.640)] = "patch"
    parts[moustache] = "moustache"
    parts[(y <= neck_line) & (y > neck_line - 0.018)] = "neck"
    ears = (x > 0.0735) & (y > 0.694)
    density = np.ones(len(x))
    density[parts == "neck"] = 0.35
    density[parts == "cheek"] = 0.75
    density *= np.where(moustache, 0.35 + 0.65 * smoothstep(0.0015, 0.006, x), 1.0)
    edge = np.minimum(np.abs(y - cheek_line), 0.006) / 0.006
    density *= np.where(moustache | (parts == "neck"), 1.0, 0.25 + 0.75 * edge)
    keep = outside & ~lip & ~ears & (parts != "") & (generator.random(len(x)) < density)
    index = np.nonzero(keep)[0]
    cloud, parts = cloud.subset(index), parts[index]
    order = spread_order(cloud.points, COUNTS["beard"])
    cloud, parts = cloud.subset(order), parts[order]
    x, side = np.abs(cloud.points[:, 0]), np.sign(cloud.points[:, 0])
    down = np.stack([np.zeros(len(x)), np.full(len(x), -1.0), np.full(len(x), 0.12)], axis=1)
    combed = np.stack([side * (0.35 + 22 * x), np.full(len(x), -0.75), np.zeros(len(x))], axis=1)
    directions = np.where((parts == "moustache")[:, None], combed, down)
    directions = unit(directions + generator.normal(0, 0.16, directions.shape)) + cloud.normals * 0.55
    threshold = np.array([BEARD_PARTS[part] for part in parts])
    length = np.array([{"moustache": 0.45, "patch": 0.6, "sideburn": 0.4, "cheek": 0.6}.get(p, 1.0) for p in parts])
    length *= 0.18 + 0.82 * smoothstep(*BEARD_LENGTHENS, cloud.points[:, 2])
    return follicle_group(arguments[0], cloud, directions, threshold, length * (1 - 0.3 * generator.random(len(x))))


def _segment(points, start, end):
    axis = end - start
    t = ((points - start) @ axis) / (axis @ axis)
    return t, np.linalg.norm(points - (start + np.clip(t, 0, 1)[:, None] * axis), axis=1)


def _body(arguments, centres, skin, generator):
    region = skin & (centres[:, 1] < 0.56)
    cloud = Candidates(*arguments, region, 260000, generator)
    points = cloud.points * np.array([1.0, 1.0, 1.0])
    side = np.sign(points[:, 0])
    points[:, 0] = np.abs(points[:, 0])
    normals = cloud.normals * np.stack([side, np.ones(len(side)), np.ones(len(side))], axis=1)
    x, y, z = points.T
    shoulder, elbow, wrist = np.array([[0.168, 0.525, 0.015], [0.313, 0.349, 0.013], [0.431, 0.245, 0.176]])
    upper_t, upper_d = _segment(points, shoulder, elbow)
    lower_t, lower_d = _segment(points, elbow, wrist)
    strength = np.zeros(len(x))
    length = np.full(len(x), 0.6)
    directions = np.zeros((len(x), 3))
    directions[:, 1] = -1.0
    dorsal = np.clip(normals @ unit(np.array([0.75, 0.55, -0.35])) * 0.5 + 0.5, 0, 1)
    arm = (upper_d < 0.075) & (x > 0.215) & (y > 0.2)
    strength = np.where(arm, 0.10 + 0.28 * dorsal * smoothstep(0.3, 0.9, upper_t), strength)
    directions[arm] = elbow - shoulder
    fore = (lower_d < 0.07) & (lower_t > 0.0) & (lower_t < 0.98) & (lower_d < upper_d + 0.02) & (x > 0.28)
    strength = np.where(fore, 0.25 + 0.68 * dorsal, strength)
    directions[fore] = unit(wrist - elbow) + np.array([0.15, -0.45, 0.0])
    length[fore] = 0.62
    leg = (y < 0.02) & (y > -0.755) & (x < 0.28)
    shin = smoothstep(-0.30, -0.40, y)
    strength = np.where(leg, (0.40 + 0.18 * np.clip(normals[:, 2], 0, 1)) * (1 - shin) + 0.9 * shin, strength)
    strength = np.where(leg, strength * smoothstep(0.01, -0.14, y), strength)
    knee = np.exp(-(((y + 0.37) / 0.035) ** 2)) * np.clip(normals[:, 2], 0, 1)
    strength = np.where(leg, strength * (1 - 0.7 * knee) * (1 - smoothstep(-0.70, -0.75, y)), strength)
    length[leg] = 0.75
    torso = (y >= 0.02) & (y < 0.53) & ~arm & ~fore & (x < 0.23)
    front = smoothstep(-0.1, 0.5, normals[:, 2])
    chest = np.exp(-((x / 0.105) ** 2) - ((y - 0.400) / 0.070) ** 2)
    sternum = np.exp(-((x / 0.040) ** 2) - ((y - 0.395) / 0.085) ** 2)
    trail = np.exp(-((x / (0.018 + 0.10 * np.clip(0.16 - y, 0, 1))) ** 2)) * smoothstep(0.38, 0.22, y)
    belly = np.exp(-((x / 0.09) ** 2) - ((y - 0.17) / 0.10) ** 2)
    front_hair = np.maximum.reduce([0.88 * chest, 0.94 * sternum, 0.85 * trail, 0.55 * belly]) * front
    back = 0.22 * (1 - front) * np.exp(-(((x - 0.09) / 0.09) ** 2) - ((y - 0.50) / 0.07) ** 2)
    strength = np.where(torso, np.maximum(front_hair, back), strength)
    inward = np.stack([-np.clip(x * 9, 0.05, 1.0), np.where(y > 0.33, -0.35, -0.9), np.zeros(len(x))], axis=1)
    directions[torso] = inward[torso]
    length[torso] = 0.9
    keep = np.nonzero((generator.random(len(x)) < strength**1.5) & (strength > 0.05))[0]
    keep = keep[: COUNTS["body"]]
    directions[:, 0] *= side
    cloud, strength, directions, length = cloud.subset(keep), strength[keep], directions[keep], length[keep]
    directions = unit(directions)
    directions -= (directions * cloud.normals).sum(axis=1, keepdims=True) * cloud.normals
    directions = unit(directions + generator.normal(0, 0.28, directions.shape)) + cloud.normals * 0.5
    threshold = np.clip(1.0 - strength + generator.random(len(strength)) * 0.55 * strength, 0.02, 1.0)
    order = np.argsort(threshold)
    length = length * (1 - 0.45 * generator.random(len(length)))
    return follicle_group(arguments[0], cloud.subset(order), directions[order], threshold[order], length[order])
