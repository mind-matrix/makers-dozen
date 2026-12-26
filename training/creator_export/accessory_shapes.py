"""The solids that accessories are modelled from: sweeps, bands, lathes, sheets, blocks, balls and cut stones.

A `Solid` is a triangle mesh in metres whose corners also know a place on the material, in metres, for its grain or
weave, and which of the accessory's materials it is made of. Normals follow from the shape: edges sharper than
`CREASE` stay sharp.
"""

import dataclasses

import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from scipy.spatial import ConvexHull, Delaunay

# Twice the area of the smallest triangle that is kept, in square metres.
LEAST_AREA = 1e-12
# How much the corner of a sliver counts towards the normal there at least, in radians.
LEAST_ANGLE = 1e-4
CREASE = 38.0
"""The angle between two triangles, in degrees, from which on their edge is sharp."""


@dataclasses.dataclass
class Solid:
    """`pivots` are the places that decide how each point moves along with the body: a point that has another's moves
    as that does, so that what shares one keeps its shape."""

    points: np.ndarray
    faces: np.ndarray
    places: np.ndarray
    materials: np.ndarray
    pivots: np.ndarray

    def moved(self, turn=None, shift=(0.0, 0.0, 0.0), scale=1.0):
        """The solid scaled, turned by the matrix `turn` and then moved by `shift`."""
        turn = np.eye(3) if turn is None else np.asarray(turn)
        scale = np.broadcast_to(np.asarray(scale, dtype=float), 3)
        faces = self.faces if np.linalg.det(turn) * np.prod(scale) > 0.0 else self.faces[:, ::-1]
        move = lambda points: (points * scale) @ turn.T + np.asarray(shift)
        places = self.places * np.abs(scale).mean()
        return dataclasses.replace(self, points=move(self.points), pivots=move(self.pivots), places=places, faces=faces)

    def bent(self, function):
        """The solid with every point and pivot where `function` takes it."""
        return dataclasses.replace(self, points=function(self.points), pivots=function(self.pivots))

    def held(self, pivot=None):
        """The solid as one stiff piece, which moves as `pivot` does, or else as its middle."""
        middle = (self.points.min(axis=0) + self.points.max(axis=0)) / 2.0 if pivot is None else np.asarray(pivot)
        return dataclasses.replace(self, pivots=np.broadcast_to(middle, self.points.shape).copy())

    def mirrored(self):
        """The solid on the other side of the body."""
        return self.moved(scale=(-1.0, 1.0, 1.0))


def solid(points, faces, places=None, material=0):
    points = np.asarray(points, dtype=float)
    places = np.zeros((len(points), 2)) if places is None else np.asarray(places, dtype=float)
    return Solid(points, np.asarray(faces, dtype=int), places, np.full(len(points), material), points.copy())


def joined(*solids):
    """All `solids`, which may be lists of them, as one."""
    flat = []
    for one in solids:
        flat.extend(
            [joined(*one)] if isinstance(one, (list, tuple)) and len(one) else [one] if isinstance(one, Solid) else []
        )
    starts = np.cumsum([0] + [len(one.points) for one in flat])
    fields = ("points", "places", "materials", "pivots")
    gathered = {name: np.concatenate([getattr(one, name) for one in flat]) for name in fields}
    return Solid(faces=np.concatenate([one.faces + start for one, start in zip(flat, starts)]), **gathered)


def unit(vectors):
    return vectors / np.maximum(np.linalg.norm(vectors, axis=-1, keepdims=True), 1e-12)


def about(axis, degrees):
    """The matrix that turns by `degrees` about `axis`."""
    x, y, z = unit(np.asarray(axis, dtype=float))
    angle = np.radians(degrees)
    cross = np.array([[0.0, -z, y], [z, 0.0, -x], [-y, x, 0.0]])
    return np.eye(3) + np.sin(angle) * cross + (1.0 - np.cos(angle)) * cross @ cross


def frame(forward, up):
    """The matrix that takes z to `forward` and y as close to `up` as that lets it."""
    forward = unit(np.asarray(forward, dtype=float))
    right = unit(np.cross(np.asarray(up, dtype=float), forward))
    return np.stack([right, np.cross(forward, right), forward], axis=1)


def grid(points, places=None, material=0, closed=(False, False)):
    """A sheet through `points`, rows by columns, whose outside is where columns go to the right and rows go down."""
    rows, columns = points.shape[:2]
    index = np.arange(rows * columns).reshape(rows, columns)
    if closed[0]:
        index = np.concatenate([index, index[:1]])
    if closed[1]:
        index = np.concatenate([index, index[:, :1]], axis=1)
    a, b, c, d = index[:-1, :-1], index[1:, :-1], index[1:, 1:], index[:-1, 1:]
    faces = np.concatenate([np.stack([a, b, c], axis=-1).reshape(-1, 3), np.stack([a, c, d], axis=-1).reshape(-1, 3)])
    if places is None:
        across = np.concatenate([np.zeros((rows, 1)), np.linalg.norm(np.diff(points, axis=1), axis=2)], axis=1)
        down = np.concatenate([np.zeros((1, columns)), np.linalg.norm(np.diff(points, axis=0), axis=2)])
        places = np.stack([np.cumsum(across, axis=1), np.cumsum(down, axis=0)], axis=2)
    corners = points.reshape(-1, 3)
    spread = np.linalg.norm(
        np.cross(corners[faces[:, 1]] - corners[faces[:, 0]], corners[faces[:, 2]] - corners[faces[:, 0]]), axis=1
    )
    return solid(corners, faces[spread > 1e-13], places.reshape(-1, 2), material)


def taut(points, middle, first, second, turns):
    """Where a band pulled tight around `points`, which lie in one plane, runs in the directions `turns`, in radians
    from `first` to `second` around `middle`, and the ways out of it there."""
    first, second = np.asarray(first, dtype=float), np.asarray(second, dtype=float)
    flat = np.stack([(points - middle) @ first, (points - middle) @ second], axis=1)
    corners = flat[ConvexHull(flat).vertices]
    ends = np.roll(corners, -1, axis=0)
    ways = np.stack([np.cos(turns), np.sin(turns)], axis=1)
    side = np.stack([ends[:, 1] - corners[:, 1], corners[:, 0] - ends[:, 0]], axis=1)
    side /= np.maximum(np.linalg.norm(side, axis=1, keepdims=True), 1e-15)
    speed = ways @ side.T
    away = np.where(speed > 1e-9, (side * corners).sum(axis=1) / np.maximum(speed, 1e-9), np.inf)
    edge, away = away.argmin(axis=1), away.min(axis=1)
    lift = lambda two: two[:, :1] * first + two[:, 1:] * second
    return middle + lift(ways * away[:, None]), lift(side[edge])


def rounded(width, height, radius, steps=3):
    """The outline of a rounded rectangle, counter-clockwise."""
    radius = min(radius, width / 2.0 - 1e-6, height / 2.0 - 1e-6)
    turns = np.radians(np.linspace(0.0, 90.0, steps + 1))
    corner = np.stack([np.cos(turns), np.sin(turns)], axis=1) * radius
    middle = np.array([width / 2.0 - radius, height / 2.0 - radius])
    quarter = [about((0, 0, 1), 90.0 * k)[:2, :2] for k in range(4)]
    signs = [(1, 1), (-1, 1), (-1, -1), (1, -1)]
    return np.concatenate([corner @ turn.T + middle * sign for turn, sign in zip(quarter, signs)])


def circle(radius, steps=12):
    turns = np.linspace(0.0, 2.0 * np.pi, steps, endpoint=False)
    return np.stack([np.cos(turns), np.sin(turns)], axis=1) * radius


class Band:
    """The middle line of a band, on whose outside other things lie: its points `curve`, the ways out there and the way
    across it, `up`. What is laid on it stands on z = 0 with y across the band, and moves as the band does there."""

    def __init__(self, curve, ways, up, closed=False):
        self.curve = np.concatenate([curve, curve[:1]]) if closed else curve
        self.ways = np.concatenate([ways, ways[:1]]) if closed else ways
        self.up, self.closed = np.asarray(up, dtype=float), closed
        steps = np.linalg.norm(np.diff(self.curve, axis=0), axis=1)
        self.runs = np.concatenate([[0.0], np.cumsum(steps)])
        self.length = self.runs[-1]

    def _at(self, runs):
        runs = runs % self.length if self.closed else runs
        nearest = np.abs(self.runs[None] - np.ravel(runs)[:, None]).argmin(axis=1)
        drawn = lambda values: np.stack([np.interp(np.ravel(runs), self.runs, column) for column in values.T], axis=1)
        return drawn(self.curve), unit(drawn(self.ways)), self.curve[nearest]

    def laid(self, one, run, lift):
        """`one` bent around the band, `run` metres from its start and `lift` outside of its middle line."""
        spots, ways, pivots = self._at(run + one.points[:, 0])
        points = spots + ways * (one.points[:, 2:] + lift) + self.up * one.points[:, 1:2]
        return dataclasses.replace(one, points=points, pivots=pivots)

    def placed(self, one, run, lift):
        """`one` unbent, `run` metres from the start of the band and `lift` outside of its middle line."""
        spots, ways, pivots = self._at(np.array([run]))
        turned = np.stack([np.cross(self.up, ways[0]), self.up, ways[0]], axis=1)
        return one.moved(turned, spots[0] + ways[0] * lift).held(pivots[0])


def frames_along(curve, closed, up=None):
    """The way along `curve` at each point, with two directions across it that turn as little as they can, or the first
    of which is `up` made square to the curve."""
    ahead = np.roll(curve, -1, axis=0) - np.roll(curve, 1, axis=0)
    if not closed:
        ahead[0], ahead[-1] = curve[1] - curve[0], curve[-1] - curve[-2]
    along = unit(ahead)
    if up is not None:
        up = np.broadcast_to(np.asarray(up, dtype=float), curve.shape)
        first = unit(up - along * (up * along).sum(axis=1, keepdims=True))
        return along, first, np.cross(along, first)
    first = np.empty_like(curve)
    start = np.eye(3)[np.argmin(np.abs(along[0]))]
    first[0] = unit(start - along[0] * (start @ along[0]))
    for k in range(1, len(curve)):
        first[k] = unit(first[k - 1] - along[k] * (first[k - 1] @ along[k]))
    if closed:
        back = unit(first[-1] - along[0] * (first[-1] @ along[0]))
        twist = np.arctan2(np.cross(first[0], back) @ along[0], first[0] @ back)
        for k in range(len(curve)):
            first[k] = about(along[k], np.degrees(-twist * k / len(curve))) @ first[k]
    return along, first, np.cross(along, first)


def sweep(curve, outline, closed=False, up=None, material=0, sizes=None, pivots=None):
    """`outline`, whose first coordinate goes along `up`, drawn along `curve`. `sizes` scales it at each point of the
    curve, by one or two numbers; what is around a point of the curve moves with that of `pivots`, or with itself."""
    curve = np.asarray(curve, dtype=float)
    along, first, second = frames_along(curve, closed, up)
    sizes = np.ones((len(curve), 2)) if sizes is None else np.asarray(sizes, dtype=float).reshape(len(curve), -1)
    sizes = np.broadcast_to(sizes, (len(curve), 2))
    drawn = outline[None] * sizes[:, None]
    points = curve[:, None] + drawn[..., :1] * first[:, None] + drawn[..., 1:] * second[:, None]
    steps = np.linalg.norm(np.diff(np.concatenate([curve, curve[:1]]), axis=0), axis=1)
    run = np.concatenate([[0.0], np.cumsum(steps)])
    edge = np.concatenate(
        [[0.0], np.cumsum(np.linalg.norm(np.diff(np.concatenate([outline, outline[:1]]), axis=0), axis=1))]
    )
    if closed:
        points = np.concatenate([points, points[:1]])
    else:
        run = run[:-1]
    points = np.concatenate([points, points[:, :1]], axis=1)
    places = np.stack(np.broadcast_arrays(edge[None], run[:, None]), axis=2)
    side = grid(points, places, material)
    pieces = [dataclasses.replace(side, faces=side.faces[:, ::-1])]
    if not closed:
        pieces += [capped(points[0, :-1], material, True), capped(points[-1, :-1], material, False)]
    swept = joined(pieces)
    held = curve if pivots is None else pivots
    middles = np.repeat(np.concatenate([held, held[:1]]) if closed else held, points.shape[1], axis=0)
    ends = [] if closed else [np.repeat(held[[k]], len(outline), axis=0) for k in (0, -1)]
    swept.pivots = np.concatenate([middles, *ends])
    return swept


def capped(outline, material=0, is_turned=False):
    """A flat or slightly curved face that fills the convex `outline`."""
    count = len(outline)
    faces = np.stack([np.zeros(count - 2, dtype=int), np.arange(1, count - 1), np.arange(2, count)], axis=1)
    return solid(outline, faces[:, ::-1] if is_turned else faces, material=material)


def tube(curve, radius, sides=8, closed=False, material=0, sizes=None):
    return sweep(curve, circle(radius, sides), closed, material=material, sizes=sizes)


def ring(radius, thickness, steps=36, sides=10, material=0):
    """A round wire around z."""
    turns = np.linspace(0.0, 2.0 * np.pi, steps, endpoint=False)
    curve = np.stack([np.cos(turns), np.sin(turns), np.zeros(steps)], axis=1) * radius
    return tube(curve, thickness, sides, True, material)


def lathe(profile, steps=32, material=0, squash=(1.0, 1.0)):
    """What `profile`, points as (distance from the axis, height), draws when it is turned about y, seen from the side
    it goes up on. `squash` scales the result along x and z."""
    profile = np.asarray(profile, dtype=float)
    turns = np.linspace(0.0, 2.0 * np.pi, steps + 1)
    round_ = np.stack([np.sin(turns) * squash[0], np.zeros(steps + 1), np.cos(turns) * squash[1]], axis=1)
    points = profile[::-1, None, :1] * round_[None] + profile[::-1, None, 1:] * np.array([0.0, 1.0, 0.0])
    across = profile[::-1, None, 0] * turns[None]
    down = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(profile[::-1], axis=0), axis=1))])
    places = np.stack(np.broadcast_arrays(across, down[:, None]), axis=2)
    return welded(grid(points, places, material))


def welded(one):
    """The solid with a single point where its sheet meets itself, so that no edge shows there. The places on the
    material may jump there."""
    _, first, same = np.unique(
        np.round(one.points * 1e7).astype(np.int64), axis=0, return_index=True, return_inverse=True
    )
    same = same.reshape(-1)
    faces = same[one.faces]
    whole = (faces[:, 0] != faces[:, 1]) & (faces[:, 1] != faces[:, 2]) & (faces[:, 2] != faces[:, 0])
    return Solid(one.points[first], faces[whole], one.places[first], one.materials[first], one.pivots[first])


def ball(radius, steps=12, material=0):
    rises = np.radians(np.linspace(-90.0, 90.0, steps // 2 + 1))
    return lathe(np.stack([np.cos(rises), np.sin(rises)], axis=1) * radius, steps, material)


def block(outline, depth, bevel, material=0, bevels=2):
    """`outline`, counter-clockwise in x and y, as a plate from z = 0 to `depth`. `bevel` rounds its upper edge."""
    outline = np.asarray(outline, dtype=float)
    ahead = unit(np.roll(outline, -1, axis=0) - outline)
    behind = np.roll(ahead, 1, axis=0)
    inward = unit(np.stack([-(ahead + behind)[:, 1], (ahead + behind)[:, 0]], axis=1))
    cosine = np.maximum((inward * np.stack([-ahead[:, 1], ahead[:, 0]], axis=1)).sum(axis=1, keepdims=True), 0.4)
    turns = np.radians(np.linspace(0.0, 90.0, bevels + 1))
    rows = [(0.0, 0.0)] + [(bevel * (1.0 - np.cos(t)), depth - bevel + bevel * np.sin(t)) for t in turns]
    rings = [
        np.concatenate([outline + inward / cosine * inset, np.full((len(outline), 1), z)], axis=1) for inset, z in rows
    ]
    wall = welded(grid(np.stack(rings[::-1]), None, material, (False, True)))
    top, bottom = filled(rings[-1], material), filled(rings[0], material, True)
    return joined(wall, top, bottom)


def filled(outline, material=0, is_turned=False):
    """The flat face within `outline`, which may have dents, counter-clockwise in x and y."""
    flat = outline[:, :2]
    corners = Delaunay(flat).simplices
    middles = flat[corners].mean(axis=1)
    corners = corners[within(middles, flat)]
    a, b, c = (flat[corners[:, k]] for k in range(3))
    turned = (b - a)[:, 0] * (c - a)[:, 1] - (b - a)[:, 1] * (c - a)[:, 0] < 0.0
    corners[turned] = corners[turned][:, ::-1]
    return solid(outline, corners[:, ::-1] if is_turned else corners, flat, material)


def slab(points, thickness, places=None, material=0, inner=None, closed=(False, False)):
    """A sheet through `points`, laid out as `grid` takes them, with its own thickness towards its inside. `inner` is
    the material of the inside and the edges. A sheet whose first and last columns meet has no edge there."""
    inner = material if inner is None else inner
    meets = closed[1] or np.allclose(points[:, 0], points[:, -1], atol=1e-7)
    outer = grid(points, places, material, closed)
    normals = np.zeros_like(outer.points)
    a, b, c = (outer.points[outer.faces[:, k]] for k in range(3))
    for corner in range(3):
        np.add.at(normals, outer.faces[:, corner], np.cross(b - a, c - a))
    _, same = np.unique(np.round(outer.points * 1e7).astype(np.int64), axis=0, return_inverse=True)
    together = np.zeros((same.max() + 1, 3))
    np.add.at(together, same.reshape(-1), normals)
    depth = np.broadcast_to(np.asarray(thickness, dtype=float), points.shape[:2]).reshape(-1, 1)
    below = (outer.points - unit(together[same.reshape(-1)]) * depth).reshape(points.shape)
    under = grid(below, places, inner, closed)
    under.faces = under.faces[:, ::-1]
    pieces = [outer, under]
    edges = [] if closed[0] else [(points[0], below[0], True), (points[-1], below[-1], False)]
    edges += [] if meets else [(points[:, 0], below[:, 0], False), (points[:, -1], below[:, -1], True)]
    for upper, lower, turned in edges:
        edge = grid(
            np.stack([upper, lower]), None, inner, (False, closed[1] if len(upper) == points.shape[1] else False)
        )
        pieces.append(dataclasses.replace(edge, faces=edge.faces[:, ::-1]) if turned else edge)
    whole = joined(pieces)
    middles = (points + below).reshape(-1, 3) / 2.0
    whole.pivots[: 2 * len(middles)] = np.concatenate([middles, middles])
    return whole


def within(points, outline):
    """Which of `points` are inside of `outline`."""
    ends = np.roll(outline, -1, axis=0)
    above = (outline[None, :, 1] > points[:, None, 1]) != (ends[None, :, 1] > points[:, None, 1])
    rise = np.where(np.abs(ends[:, 1] - outline[:, 1]) < 1e-15, 1e-15, ends[:, 1] - outline[:, 1])
    at = outline[None, :, 0] + (points[:, None, 1] - outline[None, :, 1]) / rise * (ends[:, 0] - outline[:, 0])
    return (above & (points[:, None, 0] < at)).sum(axis=1) % 2 == 1


def cut_stone(radius, material=0, sides=8):
    """A stone in the brilliant cut, seen from +z, its widest part at z = 0."""
    turn = lambda count, start: np.radians(start + np.arange(count) * 360.0 / count)
    at = lambda angles, r, z: (
        np.stack([np.cos(angles) * r, np.sin(angles) * r, np.full(len(angles), z)], axis=1) * radius
    )
    table = at(turn(sides, 0.0), 0.56, 0.34)
    star = at(turn(sides, 180.0 / sides), 0.80, 0.20)
    girdle = at(turn(2 * sides, 0.0), 1.0, 0.03)
    under = at(turn(2 * sides, 0.0), 1.0, -0.03)
    tip = np.array([[0.0, 0.0, -0.86]]) * radius
    points = np.concatenate([table, star, girdle, under, tip])
    t, s, g, u, p = 0, sides, 2 * sides, 4 * sides, 6 * sides
    faces = [(t, t + k, t + k + 1) for k in range(1, sides - 1)]
    for k in range(sides):
        after = (k + 1) % sides
        faces += [(t + k, s + k, t + after), (t + k, g + 2 * k, s + k), (t + after, s + k, g + 2 * after)]
        faces += [(s + k, g + 2 * k, g + 2 * k + 1), (s + k, g + 2 * k + 1, g + 2 * after)]
    for k in range(2 * sides):
        after = (k + 1) % (2 * sides)
        faces += [(g + k, u + k, u + after), (g + k, u + after, g + after), (u + k, p, u + after)]
    one = solid(points, faces, points[:, :2], material)
    apart = one.faces.reshape(-1)
    return solid(points[apart], np.arange(len(apart)).reshape(-1, 3), points[apart][:, :2], material).held()


def with_normals(one):
    """The points of the solid with their normals, split where edges are sharp, and its triangles that have an area:
    (indices into the points, normals, faces)."""
    a, b, c = (one.points[one.faces[:, k]] for k in range(3))
    crossed = np.cross(b - a, c - a)
    has_area = np.linalg.norm(crossed, axis=1) > LEAST_AREA
    a, b, c, facing, flat = a[has_area], b[has_area], c[has_area], unit(crossed[has_area]), one.faces[has_area]
    count = len(flat)
    _, together = np.unique(np.round(one.points * 1e7).astype(np.int64), axis=0, return_inverse=True)
    corners = together.reshape(-1)[flat.reshape(-1)]
    owners = np.repeat(np.arange(count), 3)
    order = np.lexsort((owners, corners))
    starts = np.flatnonzero(np.r_[True, np.diff(corners[order]) != 0])
    sizes = np.diff(np.r_[starts, len(order)])
    links = [np.empty((0, 2), dtype=int)]
    for size in np.unique(sizes):
        groups = order[starts[sizes == size][:, None] + np.arange(size)]
        for i in range(size):
            for j in range(i + 1, size):
                near = (facing[owners[groups[:, i]]] * facing[owners[groups[:, j]]]).sum(axis=1) > np.cos(
                    np.radians(CREASE)
                )
                links.append(groups[near][:, [i, j]])
    links = np.concatenate(links)
    pairs = coo_matrix((np.ones(len(links)), links.T), (len(corners), len(corners)))
    kinds, part = connected_components(pairs, directed=False)
    sides = [np.linalg.norm(p - q, axis=1) for p, q in ((b, c), (c, a), (a, b))]
    lengths = np.stack(sides, axis=1)
    cosines = [
        (lengths[:, (k + 1) % 3] ** 2 + lengths[:, (k + 2) % 3] ** 2 - lengths[:, k] ** 2)
        / np.maximum(2.0 * lengths[:, (k + 1) % 3] * lengths[:, (k + 2) % 3], 1e-15)
        for k in range(3)
    ]
    angles = np.maximum(np.arccos(np.clip(np.stack(cosines, axis=1), -1.0, 1.0)), LEAST_ANGLE).reshape(-1)
    normals = np.stack([np.bincount(part, facing[owners, axis] * angles, kinds) for axis in range(3)], axis=1)
    kept, faces = np.unique(np.stack([flat.reshape(-1), part], axis=1), axis=0, return_inverse=True)
    return kept[:, 0], unit(normals)[kept[:, 1]], faces.reshape(-1, 3)
