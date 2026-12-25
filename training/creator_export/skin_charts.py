"""Lays the skin out flat, part by part, so that a tattoo or a scar keeps its shape and size on it, as `charts.mdca`.

Each chart is a part of the skin in metres as someone who faces it sees it: x to the right, y down. It starts as the
wall of a cylinder around a limb, or as seen from one side, and is then made as rigid as it can be on an average adult.
Charts of limbs go round them more than once, so that nothing ends where they were cut open.
"""

import argparse
import dataclasses
import pathlib

import numpy as np
from scipy.sparse import coo_matrix, csr_matrix
from scipy.sparse.csgraph import connected_components
from scipy.interpolate import make_interp_spline
from scipy.sparse.linalg import splu
from scipy.spatial import cKDTree

from container import ArrayWriter, read_arrays

ADULT = {
    "african": 1.0 / 3.0, "asian": 1.0 / 3.0, "caucasian": 1.0 / 3.0, "male": 0.5, "female": 0.5, "young": 1.0,
    "averagemuscle": 1.0, "averageweight": 1.0, "minheight": 0.5, "maxheight": 0.5, "idealproportions": 0.5,
    "uncommonproportions": 0.5, "averagecup": 1.0, "averagefirmness": 1.0,
}
"""The body the charts are made on, as weights of the variations of the body space: in the middle of all there are, so
that no other body stretches them much."""
ROUNDS = 60
MOST_ANGLE = 235.0
"""How far to either side a chart of a limb goes round it, in degrees."""
TRUNK_ANGLE = 115.0
FACE_ANGLE = 78.0
COVERED_WITHIN = 0.004
DEEPEST = 0.009
"""What lies deeper than this below skin that is no further beside it than `COVERED_WITHIN` is not on a chart, in
metres."""
SKIRT = 3.0 / 2048.0
"""How far a chart goes on past the cuts of the texture, as a share of it: what smooths the texture reads there."""
BESIDE = 65535
"""The point of the skin of what a chart has beside it."""
REACH = 1.0
"""The largest coordinate on a chart that is stored, in metres."""


@dataclasses.dataclass(frozen=True)
class Tube:
    """A part of the body that is wrapped around a curve through `joints`, from its upper end down. It covers what
    follows `carriers` by more than half between `within`, in metres from the first joint and from the last one, up to
    `angle` degrees to either side of `out`, which is the middle of the chart."""

    joints: tuple
    out: tuple
    carriers: tuple
    within: tuple
    angle: float = MOST_ANGLE


@dataclasses.dataclass(frozen=True)
class Sheet:
    """A part of the body that is flat already, seen from `out`, with `down` as its way down from the joint `start`. It
    covers what follows `carriers` by more than half and faces the viewer. The joint `middle` lies in its middle."""

    out: tuple
    down: tuple
    carriers: tuple
    start: str
    middle: str


ARM = ("shoulder01", "upperarm", "lowerarm", "wrist")
TRUNK = ("root", "pelvis", "spine", "clavicle", "neck01", "shoulder01", "breast", "upperleg01")
SIDES = {
    "arm": Tube(("upperarm01", "lowerarm01", "wrist"), (1.0, 0.6, -0.2), ARM, (-0.05, 0.02)),
    "leg": Tube(("upperleg01", "lowerleg01", "foot"), (1.0, 0.0, 0.5), ("upperleg", "lowerleg"), (-0.04, 0.0)),
    "hand": Sheet((0.75, 0.60, 0.10), (0.35, -0.60, 0.72), ("wrist", "metacarpal", "finger"), "wrist", "finger3-1"),
    "foot": Sheet((0.10, 1.0, 0.25), (-0.12, -0.25, 1.0), ("foot", "toe"), "foot", "toe3-1"),
}
"""The charts there are on either side, as they are on the left."""
MIDDLE = {
    "front": Tube(("spine01", "root"), (0.0, 0.0, 1.0), TRUNK, (-0.16, 0.07), TRUNK_ANGLE),
    "back": Tube(("spine01", "root"), (0.0, 0.0, -1.0), TRUNK, (-0.20, 0.10), TRUNK_ANGLE),
    "neck": Tube(("neck03", "neck01"), (0.0, 0.0, -1.0), ("neck", "clavicle", "spine01", "head"), (-0.05, 0.05)),
    "face": Tube(("head", "neck03"), (0.0, 0.0, 1.0), ("head", "jaw", "cheek", "brow", "mouth", "lid"), (-0.16, 0.10),
                 FACE_ANGLE),
}
PLACES = (
    ("face", 0.0, -0.122),
    ("face", 33.0, -0.032),
    ("face", -33.0, -0.032),
    ("neck", 0.0, 0.055),
    ("neck", -88.0, 0.050),
    ("neck", 88.0, 0.050),
    ("front", 0.0, 0.035),
    ("front", 0.0, 0.270),
    ("back", 0.0, 0.050),
    ("back", 0.0, 0.330),
    ("arm", 0.0, 0.110),
    ("arm", 0.0, 0.330),
    ("hand", 0.0, 0.055),
    ("leg", 18.0, 0.290),
    ("leg", 0.0, 0.590),
    ("foot", 0.0, 0.080),
)
"""Where the middle of a mark lies that is not moved, in the order of `SkinPlace`: on which chart, how far to the
viewer's right of its middle, in degrees around a tube and in metres on a sheet, and how far down from its first joint.
Those on a chart that is on both sides stand for the left and then the right one, whose way to the right is turned."""


def adult(body):
    """The points of the cage and the joints of the `ADULT`."""
    names = bytes(body["variations"][:, 0]).decode().split("\n")
    amounts = np.array([ADULT.get(name, 0.0) for name in names])
    shares = np.where(body["shapeMask"].astype(bool), amounts, 1.0).prod(axis=1) @ body["shapeCoefficients"]
    components = np.concatenate([body["wideComponents"], body["narrowComponents"]]) * body["componentSpans"]
    points = np.concatenate([body["cageTemplate"], body["jointTemplate"]]).astype(np.float64)
    points += (shares @ components).reshape(-1, 3)
    return np.split(points, [len(body["cageTemplate"])])


class Skin:
    """The skin of the `ADULT` and what of it follows which joints."""

    def __init__(self, body):
        cage, self.rest = adult(body)
        stencils = csr_matrix((body["stencilWeights"][:, 0], body["stencilVertices"][:, 0],
                               body["stencilRows"][:, 0].astype(np.int64)))
        self.points = stencils @ cage
        self.corners = body["triangles"].astype(np.int64)
        self.sources = body["renderSources"][:, 0].astype(np.int64)
        self.faces = self.sources[self.corners]
        self.uvs = body["renderUvs"] / 65535.0
        self.names = bytes(body["joints"][:, 0]).decode().split("\n")
        carried = np.concatenate([np.eye(body["fleshLimbs"].shape[1]), body["fleshLimbs"]])
        influence = np.zeros((len(self.points), len(self.names)))
        np.add.at(influence, (np.arange(len(self.points))[:, None], body["surfaceJoints"].astype(int)),
                  body["surfaceWeights"] / 255.0)
        self.influence = influence @ carried
        normals = np.cross(self.points[self.faces[:, 1]] - self.points[self.faces[:, 0]],
                           self.points[self.faces[:, 2]] - self.points[self.faces[:, 0]])
        self.normals = np.stack([sum(np.bincount(self.faces[:, corner], normals[:, axis], len(self.points))
                                     for corner in range(3)) for axis in range(3)], axis=1)
        self.normals /= np.maximum(np.linalg.norm(self.normals, axis=1, keepdims=True), 1e-12)

    def joint(self, name):
        return self.rest[self.names.index(name)]

    def following(self, starts, side=""):
        """How much each point follows the joints whose names start with one of `starts` and end with `side`."""
        found = [index for index, name in enumerate(self.names[: self.influence.shape[1]])
                 if name.startswith(tuple(starts)) and name.endswith(side)]
        return self.influence[:, found].sum(axis=1)


def curve_through(points, count=80):
    """`count` points on a smooth curve through `points`, and how far along it each is."""
    along = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(points, axis=0), axis=1))])
    kind = min(len(points) - 1, 2)
    curve = make_interp_spline(along, points, k=kind)(np.linspace(0.0, along[-1], count))
    way = np.gradient(curve, axis=0)
    way /= np.linalg.norm(way, axis=1, keepdims=True)
    ends = np.linspace(0.02, 0.6, 30)[:, None]
    curve = np.concatenate([curve[0] - ends[::-1] * way[0], curve, curve[-1] + ends * way[-1]])
    way = np.concatenate([np.repeat(way[:1], 30, axis=0), way, np.repeat(way[-1:], 30, axis=0)])
    run = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(curve, axis=0), axis=1))])
    return curve, way, run - run[30]


def around(points, curve, way, run, out):
    """The angle of each point around `curve` from `out` to the right of someone who looks at it from there with the
    curve's end down, in degrees; how far down it is; and how far from the curve."""
    _, near = cKDTree(curve).query(points)
    off = points - curve[near]
    down = np.einsum("pc,pc->p", off, way[near])
    off = off - way[near] * down[:, None]
    front = np.array(out)[None] - way[near] * (way[near] @ np.array(out))[:, None]
    front /= np.linalg.norm(front, axis=1, keepdims=True)
    right = np.cross(front, way[near])
    angle = np.degrees(np.arctan2((off * right).sum(axis=1), (off * front).sum(axis=1)))
    return angle, run[near] + down, np.linalg.norm(off, axis=1)


def on_the_outside(angle, down, away, mine):
    """Which points nothing else of what is `mine` covers, as the lips cover the mouth and the ears what is in them."""
    spots = np.stack([np.radians(angle) * np.median(away[mine]), down], axis=1)
    others = np.flatnonzero(mine)
    outmost = np.zeros(len(angle))
    near = cKDTree(spots[others]).query_ball_point(spots[others], COVERED_WITHIN)
    outmost[others] = [away[others[found]].max() for found in near]
    return away > outmost - DEEPEST


class Chart:
    """Triangles of the skin laid out flat: `corners` are the points of the chart, `vertices` the points of the skin
    they stand for, `faces` which of the skin's triangles each is."""

    def __init__(self, skin, faces, copies, places, guide):
        """`places` are where each corner of the triangles `faces` starts, `copies` tell apart those of one point, and
        `guide` is the angle and the way down there."""
        keys = skin.faces[faces] * 8 + copies
        found, first, corners = np.unique(keys, return_index=True, return_inverse=True)
        corners = corners.reshape(-1, 3)
        pairs = np.concatenate([corners[:, [0, 1]], corners[:, [1, 2]]])
        _, part = connected_components(coo_matrix((np.ones(len(pairs)), pairs.T), (len(found),) * 2), directed=False)
        kept = part[corners[:, 0]] == np.bincount(part[corners[:, 0]]).argmax()
        used, corners = np.unique(corners[kept], return_inverse=True)
        self.corners, self.faces = corners.reshape(-1, 3), faces[kept]
        self.vertices = found[used] // 8
        self.guide = guide.reshape(-1, 2)[first][used]
        begun = places.reshape(-1, 2)[first][used]
        self.places = laid_over(rigid(skin.points[self.vertices], self.corners, begun), begun)

    def stretch(self, points):
        """The largest and the smallest stretch of each triangle on the chart, and which are folded over."""
        flat = flattened(points[self.vertices], self.corners)
        jacobian = np.einsum("tkc,tkd->tcd", self.places[self.corners] - self.places[self.corners[:, :1]],
                             np.linalg.pinv(flat).transpose(0, 2, 1))
        values = np.linalg.svd(jacobian, compute_uv=False)
        return values[:, 0], values[:, 1], np.linalg.det(jacobian) <= 0.0


def laid_over(places, others):
    """`places` turned and moved so that they lie as close to `others` as they can."""
    middle, there = places.mean(axis=0), others.mean(axis=0)
    left, _, right = np.linalg.svd((places - middle).T @ (others - there))
    return (places - middle) @ (left @ right) + there


def flattened(points, corners):
    """Each triangle laid flat as it is seen from outside, y down, with its first corner at the origin."""
    first, second = (points[corners[:, k]] - points[corners[:, 0]] for k in (1, 2))
    length = np.maximum(np.linalg.norm(first, axis=1), 1e-9)
    along = (first * second).sum(axis=1) / length
    up = np.linalg.norm(np.cross(first, second), axis=1) / length
    nothing = np.zeros(len(corners))
    return np.stack([np.stack([nothing, nothing], axis=1), np.stack([length, nothing], axis=1),
                     np.stack([along, -up], axis=1)], axis=1)


def rigid(points, corners, places):
    """`places` moved until every triangle is as close to its shape in space as it can be (Liu et al. 2008, "A
    Local/Global Approach to Mesh Parameterization")."""
    flat = flattened(points, corners)
    count = len(points)
    weights = np.empty((len(corners), 3))
    for k in range(3):
        a, b = flat[:, (k + 1) % 3] - flat[:, k], flat[:, (k + 2) % 3] - flat[:, k]
        size = np.maximum(np.abs(a[:, 0] * b[:, 1] - a[:, 1] * b[:, 0]), 1e-12)
        weights[:, k] = np.clip((a * b).sum(axis=1) / size, 0.02, 20.0)
    ends = [(corners[:, (k + 1) % 3], corners[:, (k + 2) % 3]) for k in range(3)]
    rows = np.concatenate([np.concatenate([a, b, a, b]) for a, b in ends])
    columns = np.concatenate([np.concatenate([a, b, b, a]) for a, b in ends])
    values = np.concatenate([np.concatenate([w, w, -w, -w]) for w in weights.T])
    held = coo_matrix(([1.0], ([0], [0])), (count, count))
    solve = splu((coo_matrix((values, (rows, columns)), (count, count)) + held).tocsc())
    sides = np.stack([flat[:, (k + 1) % 3] - flat[:, (k + 2) % 3] for k in range(3)], axis=1)
    for _ in range(ROUNDS):
        laid = np.stack([places[a] - places[b] for a, b in ends], axis=1)
        fit = np.einsum("tk,tkc,tkd->tcd", weights, laid, sides)
        cosine, sine = fit[:, 0, 0] + fit[:, 1, 1], fit[:, 1, 0] - fit[:, 0, 1]
        size = np.maximum(np.hypot(cosine, sine), 1e-12)
        cosine, sine = cosine / size, sine / size
        turned = np.stack([cosine[:, None] * sides[..., 0] - sine[:, None] * sides[..., 1],
                           sine[:, None] * sides[..., 0] + cosine[:, None] * sides[..., 1]], axis=2)
        turned *= weights[..., None]
        pull = np.zeros((count, 2))
        for k, (a, b) in enumerate(ends):
            np.add.at(pull, a, turned[:, k])
            np.add.at(pull, b, -turned[:, k])
        pull[0] += places[0]
        places = solve.solve(pull)
    return places


def tube_chart(skin, tube, side):
    """The chart of `tube` on `side`: L, R or none."""
    ending = f".{side}" if side else ""
    curve, way, run = curve_through(np.array([skin.joint(name + ending) for name in tube.joints]))
    length = run[-31]
    out = np.array(tube.out) * [-1.0 if side == "R" else 1.0, 1.0, 1.0]
    angle, down, away = around(skin.points, curve, way, run, out)
    mine = skin.following(tube.carriers, ending) > 0.5
    mine &= (down > tube.within[0]) & (down < length + tube.within[1])
    mine &= on_the_outside(angle, down, away, mine)
    faces = np.flatnonzero(mine[skin.faces].all(axis=1))
    corners = skin.faces[faces]
    turns = np.round((angle[corners[:, :1]] - angle[corners]) / 360.0).astype(int)
    kept, copies = [], []
    for shift in (-1, 0, 1):
        whole = angle[corners] + 360.0 * (turns + shift)
        fits = (np.abs(whole) < tube.angle).all(axis=1)
        kept.append(faces[fits])
        copies.append((turns + shift)[fits])
    faces, copies = np.concatenate(kept), np.concatenate(copies)
    whole = angle[skin.faces[faces]] + 360.0 * copies
    radius = np.median(away[mine])
    lies = down[skin.faces[faces]]
    begun = np.stack([np.radians(whole) * radius, lies], axis=2)
    return Chart(skin, faces, copies + 3, begun, np.stack([whole, lies], axis=2))


def sheet_chart(skin, sheet, side):
    """The chart of `sheet` on `side`: L or R."""
    mirror = [-1.0 if side == "R" else 1.0, 1.0, 1.0]
    out, down = np.array(sheet.out) * mirror, np.array(sheet.down) * mirror
    out = out / np.linalg.norm(out)
    down = down - out * (down @ out)
    down /= np.linalg.norm(down)
    mine = (skin.following(sheet.carriers, f".{side}") > 0.5) & (skin.normals @ out > 0.05)
    faces = np.flatnonzero(mine[skin.faces].all(axis=1))
    off = skin.points[skin.faces[faces]] - skin.joint(f"{sheet.start}.{side}")
    right = -np.cross(out, down)
    lies = np.stack([off @ right, off @ down], axis=2)
    middle = skin.joint(f"{sheet.middle}.{side}") - skin.joint(f"{sheet.start}.{side}")
    return Chart(skin, faces, np.zeros_like(skin.faces[faces]), lies, lies - [middle @ right, 0.0])


def charts_of(skin):
    """Every chart by its name, those of the middle first and then those of either side."""
    charts = {name: tube_chart(skin, tube, "") for name, tube in MIDDLE.items()}
    for side in "LR":
        for name, part in SIDES.items():
            chart = tube_chart if isinstance(part, Tube) else sheet_chart
            charts[f"{name}.{side}"] = chart(skin, part, side)
    return charts


def middle_of(chart, right, down):
    """The point of `chart` that lies `right` of its middle and `down` in its guide, and by how much the chart is
    turned there, in radians."""
    wanted = np.array([right, down])
    scale = [1.0 / 600.0 if np.abs(chart.guide[:, 0]).max() > 2.0 else 1.0, 1.0]
    away, near = cKDTree(chart.guide * scale).query(wanted * scale, 24)
    weights = np.exp(-((away / away[8]) ** 2))[:, None]
    terms = np.concatenate([np.ones((len(near), 1)), (chart.guide[near] - wanted) * scale], axis=1)
    fit = np.linalg.lstsq(terms * weights, chart.places[near] * weights, rcond=None)[0]
    return np.concatenate([fit[0], [np.arctan2(-fit[2, 0], fit[2, 1])]])


def places_of(charts):
    """The number of the chart of each place, and the middle of the place there."""
    names, numbers, middles = list(charts), [], []
    for chart, right, down in PLACES:
        for name, turn in [(chart, 1.0)] if chart in charts else [(f"{chart}.L", -1.0), (f"{chart}.R", 1.0)]:
            numbers.append(names.index(name))
            middles.append(middle_of(charts[name], right * turn, down))
    return np.array(numbers, dtype=np.uint8), np.array(middles, dtype=np.float32)


def seams_of(skin):
    """The sides of the triangles, as triangle and corner, where the texture is cut."""
    edges = np.sort(np.stack([skin.corners, np.roll(skin.corners, -1, axis=1)], axis=2), axis=2)
    keys = edges[..., 0] * len(skin.uvs) + edges[..., 1]
    _, ids, uses = np.unique(keys, return_inverse=True, return_counts=True)
    return uses[ids.reshape(keys.shape)] == 1


def drawn(skin, chart, seams):
    """The places in the texture and on the chart of the points of `chart` as they are drawn, the points of the skin
    they are, and its triangles. It goes on past the cuts of the texture."""
    corners = skin.corners[chart.faces]
    keys, first, ids = np.unique(corners.astype(np.int64) * len(chart.vertices) + chart.corners, return_index=True,
                                 return_inverse=True)
    uvs = skin.uvs[corners.reshape(-1)[first]]
    places = chart.places[chart.corners.reshape(-1)[first]]
    vertices = chart.vertices[chart.corners.reshape(-1)[first]]
    triangles = ids.reshape(-1, 3)
    faces, side = np.nonzero(seams[chart.faces])
    a, b, c = (triangles[faces, (side + k) % 3] for k in range(3))
    along = uvs[b] - uvs[a]
    length = np.maximum(np.linalg.norm(along, axis=1, keepdims=True), 1e-9)
    outward = np.stack([along[:, 1], -along[:, 0]], axis=1) / length
    inside = np.einsum("ec,ec->e", uvs[c] - uvs[a], outward)
    outward *= -np.sign(inside)[:, None]
    height = np.maximum(np.abs(inside), 1e-5)[:, None]
    foot = np.einsum("ec,ec->e", uvs[c] - uvs[a], along)[:, None] / length**2
    out = places[a] + (places[b] - places[a]) * foot - places[c]
    step = out * np.minimum(SKIRT / height, 3.0)
    count, extra = len(uvs), len(a)
    beyond = np.arange(extra) + count
    skirts = np.concatenate([np.stack([a, b, beyond + extra], axis=1), np.stack([a, beyond + extra, beyond], axis=1)])
    uvs = np.concatenate([uvs, uvs[a] + outward * SKIRT, uvs[b] + outward * SKIRT])
    places = np.concatenate([places, places[a] + step, places[b] + step])
    vertices = np.concatenate([vertices, np.full(2 * extra, BESIDE)])
    return uvs, places, vertices, np.concatenate([triangles, skirts])


def write(skin, path):
    charts = charts_of(skin)
    numbers, middles = places_of(charts)
    seams = seams_of(skin)
    points, sources, corners, point_starts, corner_starts = [], [], [], [0], [0]
    for chart in charts.values():
        uvs, places, vertices, triangles = drawn(skin, chart, seams)
        sources.append(vertices.astype(np.uint16))
        points.append(np.concatenate([np.round(np.clip(uvs, 0.0, 1.0) * 65535).astype(np.uint16),
                                      np.round(places / REACH * 32767).astype(np.int16).view(np.uint16)], axis=1))
        corners.append(triangles.astype(np.uint16))
        point_starts.append(point_starts[-1] + len(points[-1]))
        corner_starts.append(corner_starts[-1] + 3 * len(corners[-1]))
    out = ArrayWriter()
    out.add("points", np.concatenate(points))
    out.add("pointSources", np.concatenate(sources)[:, None])
    out.add("corners", np.concatenate(corners))
    out.add("pointStarts", np.array(point_starts, dtype=np.uint32)[:, None])
    out.add("cornerStarts", np.array(corner_starts, dtype=np.uint32)[:, None])
    out.add("placeCharts", numbers[:, None])
    out.add("placeMiddles", middles)
    out.write(path)
    return charts


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("creator", type=pathlib.Path, help="the creator's data directory, with `body.mdca` in it")
    options = parser.parse_args()
    write(Skin(read_arrays(options.creator / "body.mdca")), options.creator / "charts.mdca")


if __name__ == "__main__":
    main()
