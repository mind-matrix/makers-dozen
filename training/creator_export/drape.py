"""Loosens clothes and lets them hang: cuts a garment wider than the outfit it came from, then lets gravity and the body
of someone standing shape it. Also picks the few nodes the application swings the cloth with.

The cloth is simulated with extended position-based dynamics on the garment's cage. It is draped on the body as it
stands, because that is how clothes are mostly seen, and then taken back to the pose the rig rests in.
"""

import dataclasses

import numpy as np
import trimesh
from scipy.sparse import coo_matrix, csr_matrix, diags, identity
from scipy.sparse.csgraph import connected_components, dijkstra
from scipy.sparse.linalg import spsolve
from scipy.spatial import cKDTree

from posing import pose

NECK_FROM = 0.35
STEP = 1.0 / 60.0
STEPS = 260
PASSES = 30
GRAVITY = 9.81
CRUSH = 0.16
BENDING = 1.0
LEAST_LENGTH = 0.8
DAMPING = 2.2
THICKNESS = 0.0035
GRIP = 0.6
RIPPLE = 0.012
IRONING = 4
IRON = 0.4
IRON_REACH = 0.045
HOLD_PASSES = 8.0
SETTLING = 3
SPAN_REACH = 0.065
WAIST_REACH = 0.03
WAIST_ROWS = 28
WAIST_COLUMNS = 13
FORWARDS = (0.05, 0.45)
IRONING_PASSES = 16
IRON = 0.6
WIDER_SHARE = 0.55
WIDER_BY = 0.014
WIDER_REACH = 0.045
BACKWARDS = (0.15, 0.45)
BESIDE_ARMPIT = (0.09, 0.18)
LAYER_REACH = 0.007
BUTTON_REACH = 0.020
SMALL_PART = 0.12
NODE_SPACING = 0.055
NODE_NEIGHBOURS = 4
SHARE_BLURS = 4
LAYERS_APART = 0.05
UNDER_SHOULDER = 0.085
UNDERARM_REACH = 0.07
UNDERARM_SPREAD = 0.02
BESIDE_HEM = (0.015, 0.065)
UNDERARM_PASSES = 40
UNDERARM_SKIN = 0.004
CREASE = (0.04, 0.115)
HEM_RINGS = 6
HEM_WAVES = 2
HEM_ROUND = 4
HEM_SLANT = 0.35
HEM_FROM = 0.05
HEM_ROOM = 0.009
COLLAR_SKIN = 0.004
COLLAR_REACH = (0.03, 0.10)
COLLAR_PASSES = 8
WAISTBAND_SKIN = 0.003
"""How far off the skin a waistband lies."""
WAISTBAND_KEEPS = 0.2
"""The share kept of what a waistband stands off further than that, which holds its layers in order."""
WAISTBAND_REACH = (0.025, 0.085)
WAIST_RIM = 0.05
"""How far below the highest point of a garment for the legs the edge around its waist goes."""
HEM_LOOSE = (0.03, 0.17)
HEM_PASSES = 70
ARMPIT_CALM = (0.10, 0.23)
CUFF = (0.0, 0.28)
CUFF_REACH = 0.11
LIMBS = {
    "arm": (("shoulder01", "upperarm01", "upperarm02", "lowerarm01", "lowerarm02", "wrist"), "upperarm01", "wrist"),
    "leg": (("upperleg01", "upperleg02", "lowerleg01", "lowerleg02", "foot"), "upperleg01", "foot"),
}


@dataclasses.dataclass
class Loose:
    """How loose a garment is. `trunk`, `sleeve` and `leg` are how much wider it is around them than the outfit;
    `straight`, from 0 to 1, how much of its waist is as wide as its chest; `flare` how much wider a skirt is at its
    hem; `length` how much longer it is; `swing` the furthest its hem can swing, in metres; `drapes` whether it is hung
    anew; and `inward` the share of the way to the body its cloth may move, 0 when there are layers of its own under
    it."""

    trunk: float = 0.0
    sleeve: float = 0.0
    leg: float = 0.0
    straight: float = 0.0
    flare: float = 0.0
    length: float = 0.0
    swing: float = 0.0
    drapes: bool = True
    inward: float = 0.6


def smoothstep(low, high, value):
    share = np.clip((value - low) / (high - low), 0.0, 1.0)
    return share * share * (3.0 - 2.0 * share)


class StandingBody:
    """The default body as the first frame of the resting clip holds it."""

    def __init__(self, body, motion, surface, normals):
        self.names = bytes(body["joints"].ravel()).decode().strip("\0").split("\n")
        self.rest = body["jointTemplate"].astype(np.float64)
        parents = body["jointParents"].ravel()
        self.turns, self.moves = pose(body, motion, "idle", 0)
        self.places = np.einsum("jab,jb->ja", self.turns, self.rest) + self.moves
        carried = body["fleshLimbs"]
        self.limbs = np.concatenate([np.eye(carried.shape[1]), carried])
        influence = np.zeros((len(surface), len(parents)))
        np.add.at(influence, (np.arange(len(surface))[:, None], body["surfaceJoints"].astype(int)),
                  body["surfaceWeights"] / 255.0)
        self.bare = cKDTree(surface), surface, normals
        self.influence = influence
        turns, moves = self.skin(influence)
        self.surface = np.einsum("vab,vb->va", turns, surface) + moves
        self.normals = np.einsum("vab,vb->va", turns, normals)
        self.normals /= np.maximum(np.linalg.norm(self.normals, axis=1, keepdims=True), 1e-9)
        arms = [self.joint(f"{bone}.{side}") for side in "LR" for bone in LIMBS["arm"][0][3:]]
        wrists = [self.joint(f"wrist.{side}") for side in "LR"]
        hands = [joint for joint in range(len(parents)) if self.above(joint, parents) & set(wrists)]
        bare = self.following(influence, sorted(set(arms + hands))) < 0.05
        self.arms = sorted({*hands, *(self.joint(f"{bone}.{side}") for side in "LR" for bone in LIMBS["arm"][0][1:])})
        self.neck = [joint for joint in range(len(parents))
                     if {joint, *self.above(joint, parents)} & {self.joint("neck01")}]
        self.whole = cKDTree(self.surface), np.arange(len(surface))
        self.armless = cKDTree(self.surface[bare]), np.flatnonzero(bare)

    @staticmethod
    def above(joint, parents):
        """The joints `joint` hangs from."""
        found = set()
        while parents[joint] >= 0:
            joint = parents[joint]
            found.add(joint)
        return found

    def nearest(self, points, sleeves):
        """The skin nearest to each point and how far it is, three a point. Only `sleeves` touch forearms and hands."""
        distance, near = np.empty((len(points), 3)), np.empty((len(points), 3), dtype=int)
        for chosen, (tree, indices) in ((sleeves, self.whole), (~sleeves, self.armless)):
            if chosen.any():
                distance[chosen], found = tree.query(points[chosen], k=3)
                near[chosen] = indices[found]
        return distance, near

    def under(self, points, sleeves):
        """The direction away from the skin under each point, and how high above that skin the point is."""
        distance, near = self.nearest(points, sleeves)
        share = 1.0 / np.maximum(distance, 1e-4)
        share /= share.sum(axis=1, keepdims=True)
        normal = (self.normals[near] * share[..., None]).sum(axis=1)
        normal /= np.linalg.norm(normal, axis=1, keepdims=True)
        height = ((points - (self.surface[near] * share[..., None]).sum(axis=1)) * normal).sum(axis=1)
        return normal, height

    def joint(self, name):
        return self.names.index(name)

    def armpits(self):
        """The middle of each armpit at rest."""
        return [self.rest[self.joint(f"upperarm01.{side}")] - [0.0, UNDER_SHOULDER, 0.0] for side in "LR"]

    def underarm_ways(self):
        """For each arm at rest, its shoulder and the way from there that halves the angle between it and the trunk."""
        for side in "LR":
            shoulder, elbow = (self.rest[self.joint(f"{bone}.{side}")] for bone in ("upperarm01", "lowerarm01"))
            way = (elbow - shoulder) / np.linalg.norm(elbow - shoulder) - [0.0, 1.0, 0.0]
            way[2] = 0.0
            yield shoulder, way / np.linalg.norm(way)

    def following(self, influence, joints):
        """How much of `influence` is that of `joints` and of the flesh that lies on them."""
        return influence @ self.limbs[:, joints].sum(axis=1)

    def on_neck(self):
        """Which points of the skin the neck and the head hold, from where a collar stands off it."""
        return self.following(self.influence, self.neck) > NECK_FROM

    def on_arms(self, influence):
        """How much of `influence` the joints of the arms and hands have, from the shoulder on."""
        return self.following(influence, self.arms)

    def skin(self, influence):
        """The turn and the move of points that follow the joints by `influence`."""
        return np.einsum("vj,jab->vab", influence, self.turns), influence @ self.moves


def edges_of(quads):
    pairs = np.sort(np.concatenate([quads[:, [k, (k + 1) % 4]] for k in range(4)]), axis=1)
    return np.unique(pairs[pairs[:, 0] != pairs[:, 1]], axis=0)


def across_edges(quads):
    """Pairs of vertices on either side of each line of cloth, two edges apart."""
    follow = {}
    pairs = []
    for quad in quads:
        for k in range(4):
            a, b, c, d = quad[k], quad[(k + 1) % 4], quad[(k + 2) % 4], quad[(k + 3) % 4]
            key = (min(a, b), max(a, b))
            if key in follow:
                pairs.extend([(d if a == key[0] else c, follow[key][0]), (c if a == key[0] else d, follow[key][1])])
            else:
                follow[key] = (d, c) if a == key[0] else (c, d)
    pairs = np.array(pairs)
    return np.unique(np.sort(pairs[pairs[:, 0] != pairs[:, 1]], axis=1), axis=0)


def rims_of(quads, count):
    """The vertices along each edge the cloth ends at."""
    sides = np.sort(np.concatenate([quads[:, [k, (k + 1) % 4]] for k in range(4)]), axis=1)
    sides, uses = np.unique(sides[sides[:, 0] != sides[:, 1]], axis=0, return_counts=True)
    open_sides = sides[uses == 1]
    _, rim = connected_components(coo_matrix((np.ones(len(open_sides)), open_sides.T), (count, count)), directed=False)
    on_rim = np.unique(open_sides)
    return [on_rim[rim[on_rim] == which] for which in np.unique(rim[on_rim])]


def button_pairs(points, quads):
    """Pairs of points on the two edges of an opening that is closed, such as the front of a shirt."""
    sides, rims = edges_of(quads), rims_of(quads, len(points))
    if not rims:
        return np.zeros((0, 2), dtype=int)
    rim = np.concatenate(rims)
    beside = csr_matrix((np.ones(len(sides)), sides.T), (len(points), len(points)))
    beside = beside + beside.T + identity(len(points))
    beside = (beside @ beside @ beside).tocsr()
    _, near = cKDTree(points[rim]).query(points[rim], k=6, distance_upper_bound=BUTTON_REACH)
    pairs = set()
    for at, others in zip(rim, near):
        across = [rim[other] for other in others if other < len(rim) and beside[at, rim[other]] == 0]
        if across:
            pairs.add((min(at, across[0]), max(at, across[0])))
    return np.array(sorted(pairs), dtype=int).reshape(-1, 2)


def layer_pairs(points, quads, edges):
    """Pairs of points that lie on each other without being neighbours: doubled hems, pockets, buttoned edges."""
    near = cKDTree(points).query_pairs(LAYER_REACH, output_type="ndarray")
    count = len(points)
    keys = edges[:, 0] * count + edges[:, 1]
    near = np.sort(near, axis=1)
    near = near[~np.isin(near[:, 0] * count + near[:, 1], keys)]
    return np.unique(np.concatenate([near, button_pairs(points, quads)]), axis=0)


class Buttons:
    """Keeps the two edges of each opening that is closed as far over each other as they are in `points`."""

    def __init__(self, points, quads, turns):
        self.pairs = button_pairs(points, quads)
        first, second = self.pairs.T
        self.over = np.einsum("vab,vb->va", turns[first], points[second] - points[first])
        self.uses = np.maximum(np.bincount(self.pairs.ravel(), minlength=len(points)), 1)[:, None]

    def close(self, places, free):
        """Moves `places` back together, as far as they are `free`."""
        first, second = self.pairs.T
        off = 0.5 * (places[second] - places[first] - self.over)
        change = np.zeros_like(places)
        np.add.at(change, first, off)
        np.add.at(change, second, -off)
        return places + change / self.uses * free


def girth_profile(points, middle, level, bands=40):
    """The mean distance from `middle` of the points in bands of `level`, and the middles of the bands."""
    low, high = np.percentile(level, [0.5, 99.5])
    places = np.linspace(low, high, bands)
    band = np.clip(np.round((level - low) / max(high - low, 1e-6) * (bands - 1)).astype(int), 0, bands - 1)
    distance = np.linalg.norm(points - middle, axis=1)
    sums, counts = np.bincount(band, distance, bands), np.bincount(band, minlength=bands)
    known = counts > 2
    return places, np.interp(places, places[known], sums[known] / counts[known])


def widening(points, influence, body, loose, top):
    """How much wider each point's cloth is cut around what it covers, and the direction of that limb or the trunk."""
    axes = np.tile([0.0, 1.0, 0.0], (len(points), 1))
    wider = np.zeros(len(points))
    longer = np.zeros(len(points))
    armpit = body.rest[body.joint("upperarm01.L"), 1] - 0.10
    crotch = body.rest[body.joint("upperleg01.L"), 1] - 0.09
    arms = np.zeros(len(points))
    for side in "LR":
        bones, first, last = LIMBS["arm"]
        share = body.following(influence, [body.joint(f"{bone}.{side}") for bone in bones])
        start, end = body.rest[body.joint(f"{first}.{side}")], body.rest[body.joint(f"{last}.{side}")]
        along = (end - start) / np.linalg.norm(end - start)
        down = (points - start) @ along
        weight = share * smoothstep(0.02, 0.17, down)
        axes = axes * (1 - weight[:, None]) + along * weight[:, None]
        cuff = smoothstep(*CUFF, down / np.linalg.norm(end - start))
        wider += weight * loose.sleeve * (1.0 - cuff)
        longer += weight * loose.length * (1.0 - cuff)
        arms += share
    trunk = 1.0 - np.clip(arms, 0.0, 1.0)
    height = points[:, 1]
    if loose.trunk > 0 or loose.straight > 0:
        mine = trunk > 0.7
        middle = np.array([0.0, 0.0, 0.0]) + points[mine].mean(axis=0) * [1, 0, 1]
        flat = points * [1, 0, 1]
        places, radii = girth_profile(flat[mine], middle, height[mine])
        chested = (places > armpit - 0.12) & (places < armpit + 0.03)
        chest = radii[chested].max() if chested.any() else 0
        tube = np.maximum(chest / np.interp(height, places, radii) - 1.0, 0.0) * loose.straight
        wider += trunk * (loose.trunk + tube) * (1.0 - smoothstep(armpit - 0.02, armpit + 0.12, height))
        longer += trunk * loose.length * (1.0 - smoothstep(armpit - 0.02, armpit + 0.12, height))
    if loose.leg > 0:
        fall = 1.0 - smoothstep(crotch - 0.10, crotch + 0.06, height)
        knee = 1.0 - smoothstep(body.rest[body.joint("foot.L"), 1], crotch, height)
        wider += loose.leg * fall * (1.0 + 0.6 * knee)
        longer += loose.length * fall
    if loose.flare > 0:
        wider += loose.flare * (1.0 - smoothstep(height.min(), top - 0.06, height))
    axes /= np.linalg.norm(axes, axis=1, keepdims=True)
    return axes, wider, longer


def held(points, body, is_top):
    """How firmly each point is held by the neckline, the cuffs or the waistband, from 0 to 1."""
    if is_top:
        neck = body.rest[body.joint("neck01")]
        away = np.linalg.norm((points - neck) * [1.0, 0.0, 1.0], axis=1)
        collar = (1.0 - smoothstep(0.075, 0.115, away)) * smoothstep(neck[1] - 0.12, neck[1] - 0.05, points[:, 1])
        holds = np.maximum(collar, smoothstep(neck[1] - 0.02, neck[1], points[:, 1]))
        for side in "LR":
            elbow, wrist = (body.rest[body.joint(f"{bone}.{side}")] for bone in ("lowerarm01", "wrist"))
            down = (points - elbow) @ (wrist - elbow) / ((wrist - elbow) ** 2).sum()
            away = np.linalg.norm(points - elbow - down[:, None] * (wrist - elbow), axis=1)
            holds = np.maximum(holds, smoothstep(*CUFF, down) * (away < CUFF_REACH))
        return holds
    top = points[:, 1].max()
    return smoothstep(top - 0.055, top - 0.03, points[:, 1])


def averages(edges, count):
    """The matrix that takes the mean of the points joined to each point by `edges`."""
    beside = csr_matrix((np.ones(len(edges)), edges.T), (count, count))
    beside = beside + beside.T
    return diags(1.0 / np.maximum(np.asarray(beside.sum(axis=1)).ravel(), 1.0)) @ beside


def passes_over(reach):
    """How many passes of ironing even something out over about `reach` edges."""
    return int(np.ceil(2.0 * reach * reach / IRON))


def ironed(moves, beside, reach, free):
    """`moves`, one for each point, evened out over about `reach` edges, so that no folds are left in them. `beside` is
    from `averages`; points that are not `free` stay."""
    for _ in range(passes_over(reach)):
        moves = (moves + (beside @ moves - moves) * IRON) * free
    return moves


def waist_of_the_back(places, on_back, body):
    """How far each of `places`, as someone stands, is inside of the straight lines from the shoulder blades to the hem
    along the broad shape of the cloth that is `on_back`. Folds do not count."""
    top = body.places[body.joint("upperarm01.L")][1]
    heights = np.linspace(places[on_back, 1].min(), top, WAIST_ROWS)
    sides = np.linspace(places[on_back, 0].min(), places[on_back, 0].max(), WAIST_COLUMNS)
    grid = np.stack(np.meshgrid(sides, heights), axis=-1).reshape(-1, 2)
    apart = ((grid[:, None] - places[None, :, :2]) ** 2).sum(axis=2)
    near = np.exp(-apart / (2.0 * WAIST_REACH * WAIST_REACH)) + 1e-12
    outline = (near[:, on_back] @ -places[on_back, 2] / near[:, on_back].sum(axis=1)).reshape(WAIST_ROWS, -1)
    spanned = outline.copy()
    for low in range(WAIST_ROWS):
        for high in range(low + 2, WAIST_ROWS):
            share = np.linspace(0.0, 1.0, high - low + 1)[:, None]
            line = outline[low] * (1.0 - share) + outline[high] * share
            spanned[low : high + 1] = np.maximum(spanned[low : high + 1], line)
    return (spanned - outline).ravel() @ near / near.sum(axis=0)


def spanning_back(points, quads, influence, body, straight, is_top):
    """`points`, at rest, with the cloth of a top spanning the hollow of the back between the shoulder blades and along
    the spine instead of following it. `straight` is how much of the waist it was cut with it loses, from 0 to 1."""
    if not is_top:
        return points
    turns, moves = body.skin(influence)
    places = np.einsum("vab,vb->va", turns, points) + moves
    edges = edges_of(quads)
    beside = averages(edges, len(points))
    outwards, _ = body.under(places, np.zeros(len(points), dtype=bool))
    free = smoothstep(*BACKWARDS, -outwards[:, 2]) * (1.0 - np.clip(body.on_arms(influence), 0.0, 1.0))
    free *= (1.0 - held(points, body, is_top)) * ~under_others(points, quads, len(points))
    for armpit in body.armpits():
        free *= smoothstep(*BESIDE_ARMPIT, np.linalg.norm(points - armpit, axis=1))
    if straight > 0.0:
        places = places - (waist_of_the_back(places, free > 0.5, body) * free * straight)[:, None] * [0.0, 0.0, 1.0]
    spacing = np.linalg.norm(places[edges[:, 0]] - places[edges[:, 1]], axis=1).mean()
    for _ in range(passes_over(SPAN_REACH / spacing)):
        hollow = ((beside @ places - places) * outwards).sum(axis=1)
        places = places + (np.maximum(hollow, 0.0) * IRON * free)[:, None] * outwards
    return np.linalg.solve(turns, (places - moves)[..., None])[..., 0]


def chest_that_spans(points, influence, body):
    """How freely the front of a top spans the hollows of the chest, from 0 to 1."""
    shoulder = body.rest[body.joint("upperarm01.L")][1]
    hips = body.rest[body.joint("upperleg01.L")][1]
    outwards, _ = body.under(points, np.zeros(len(points), dtype=bool))
    free = smoothstep(*FORWARDS, outwards[:, 2]) * (1.0 - np.clip(body.on_arms(influence) * 2.0, 0.0, 1.0))
    free *= 1.0 - smoothstep(shoulder - 0.06, shoulder + 0.02, points[:, 1])
    return free * smoothstep(hips, hips + 0.10, points[:, 1])


def out_of_the_trunk(points, chest):
    """The way out of the trunk at each point: how an ellipse around the cloth that is `chest` faces there. Unlike the
    skin's own faces, these never point at each other across a hollow, so cloth moved along them does not gather."""
    around = chest > 0.01
    wide, front = np.abs(points[around, 0]).max(), points[around, 2].max()
    deep = (front - points[:, 2].min()) / 2
    middle = front - deep
    ways = np.stack([points[:, 0] / wide ** 2, np.zeros(len(points)), (points[:, 2] - middle) / deep ** 2], axis=1)
    return ways / np.maximum(np.linalg.norm(ways, axis=1, keepdims=True), 1e-9)


def chest_spanned(points, chest, ways, beside):
    """`points` with the hollows of the `chest` spanned as `Garment::iron` spans them on every body."""
    for _ in range(IRONING_PASSES):
        hollow = ((points[beside].mean(axis=1) - points) * ways).sum(axis=1)
        points = points + ways * (np.maximum(hollow, 0.0) * chest * IRON)[:, None]
    return points


def four_beside(quads, count):
    """Four neighbours of each point along the edges of `quads`: the point itself in place of those it does not have."""
    beside = np.tile(np.arange(count)[:, None], (1, 4))
    found = np.zeros(count, dtype=int)
    for a, b in np.concatenate([edges_of(quads), edges_of(quads)[:, ::-1]]):
        if found[a] < 4:
            beside[a, found[a]] = b
            found[a] += 1
    return beside


def drape(points, quads, influence, body, loose, is_top):
    """Where the cloth `points`, at rest and bound to the joints by `influence`, comes to hang. The cloth of a top
    resists folding and is evened out afterwards, so that its spare width does not gather in pleats; skirts and trousers
    keep the folds they fall in."""
    top = points[:, 1].max()
    axes, wider, longer = widening(points, influence, body, loose, top)
    edges = edges_of(quads)
    diagonals = np.concatenate([quads[:, [0, 2]], quads[:, [1, 3]]])
    diagonals = diagonals[diagonals[:, 0] != diagonals[:, 1]]
    bends = across_edges(quads)
    layers = layer_pairs(points, quads, edges)
    pairs = np.concatenate([edges, diagonals, bends, layers])
    stiffness = np.concatenate([np.full(len(edges), 1.0), np.full(len(diagonals), 0.35), np.full(len(bends), 0.35),
                                np.full(len(layers), 0.8)])
    a, b = pairs.T
    apart = points[b] - points[a]
    axis = axes[a] + axes[b]
    axis /= np.maximum(np.linalg.norm(axis, axis=1, keepdims=True), 1e-9)
    down = (apart * axis).sum(axis=1, keepdims=True) * axis
    around = apart - down
    lengths = np.linalg.norm(down * (1 + 0.5 * (longer[a] + longer[b]))[:, None]
                             + around * (1 + 0.5 * (wider[a] + wider[b]))[:, None], axis=1)
    lengths[len(pairs) - len(layers):] = np.linalg.norm(apart, axis=1)[len(pairs) - len(layers):]

    turns, moves = body.skin(influence)
    start = np.einsum("vab,vb->va", turns, points) + moves
    holds = held(points, body, is_top)
    buttons = Buttons(points, quads, turns)
    places = start.copy()
    sleeves = body.on_arms(influence) > 0.5
    _, near = body.nearest(places, sleeves)
    places += body.normals[near[:, 0]] * (0.004 + 0.05 * wider[:, None]) * (1 - holds[:, None])
    ripples = np.random.default_rng(7).normal(size=(3, 12, 3))
    ripple = np.sin(start @ ripples[0].T * 14.0 + ripples[1, :, 0]) @ ripples[2]
    places += RIPPLE * ripple / np.abs(ripple).max() * (1 - holds[:, None])
    before = places.copy()
    count = len(points)
    uses = np.bincount(np.concatenate([a, b]), np.concatenate([stiffness, stiffness]), count)[:, None]
    gap = np.full(count, THICKNESS)
    if is_top:
        waist = body.places[body.joint("root"), 1]
        gap += 0.009 * (1.0 - smoothstep(waist + 0.10, waist + 0.16, start[:, 1]))
    free = 1.0 - holds[:, None]
    woven = len(edges) + len(diagonals)
    crush = np.full(len(pairs), CRUSH)
    if is_top:
        crush[woven : woven + len(bends)] = BENDING
    graph = csr_matrix((lengths[:woven] + 1e-6, pairs[:woven].T), (count, count))
    fixed = np.flatnonzero(holds > 0.9)
    reach, _, anchors = dijkstra(graph, directed=False, indices=fixed, min_only=True, return_predecessors=True)
    loose_parts = ~np.isfinite(reach)
    reach[loose_parts], anchors[loose_parts] = 1e3, fixed[0]
    for step in range(STEPS):
        speed = (places - before) * np.exp(-DAMPING * STEP)
        before = places.copy()
        places = places + (speed + np.array([0.0, -GRAVITY, 0.0]) * STEP * STEP) * free
        for turn in range(PASSES):
            way = places[b] - places[a]
            now = np.linalg.norm(way, axis=1)
            wanted = np.where(now < lengths, lengths * LEAST_LENGTH, lengths)
            firm = stiffness * np.where(now < lengths * LEAST_LENGTH, 1.0, np.where(now < lengths, crush, 1.0))
            missing = now - np.where(firm < stiffness, lengths, wanted)
            pull = way * (firm * missing / np.maximum(now, 1e-9) * 0.5)[:, None]
            change = np.stack([np.bincount(a, pull[:, k], count) - np.bincount(b, pull[:, k], count)
                               for k in range(3)], axis=1)
            places = buttons.close(places + change / np.maximum(uses, 1e-9) * 1.7 * free, free)
        tether = places - places[anchors]
        taut = np.linalg.norm(tether, axis=1)
        places -= tether * np.maximum(1.0 - reach / np.maximum(taut, 1e-9), 0.0)[:, None] * free
        normal, height = body.under(places, sleeves)
        inside = height < gap
        places[inside] += normal[inside] * (gap - height)[inside, None]
        slide = places[inside] - before[inside]
        slide -= normal[inside] * (slide * normal[inside]).sum(axis=1, keepdims=True)
        places[inside] -= slide * GRIP
        places = places * free + start * holds[:, None]
    if not is_top:
        beside = averages(edges, count)
        for _ in range(IRONING):
            places = buttons.close(places + (beside @ places - places) * IRON * free, free)
        return np.linalg.solve(turns, (places - moves)[..., None])[..., 0]
    beside = averages(np.concatenate([edges, layers]), count)
    spacing = np.linalg.norm(apart[: len(edges)], axis=1).mean()
    places = start + ironed((places - start) * free, beside, IRON_REACH / spacing, free ** (1.0 / HOLD_PASSES))
    for _ in range(SETTLING):
        normal, height = body.under(places, sleeves)
        lift = np.maximum(gap - height, 0.0)[:, None] * normal
        places = buttons.close(places + ironed(lift * free, beside, 1.0, 1.0) * free, free)
    return np.linalg.solve(turns, (places - moves)[..., None])[..., 0]


def underarms(points, quads, body):
    """The vertex of a top in the crease of each armpit."""
    mesh = trimesh.Trimesh(points, np.concatenate([quads[:, [0, 1, 2]], quads[:, [0, 2, 3]]]), process=False)
    creases = []
    for shoulder, way in body.underarm_ways():
        off = points - shoulder
        down = off @ way
        under = (np.abs(off[:, 2]) < 0.025) & (off[:, 0] * np.sign(shoulder[0]) > -0.03)
        under = np.flatnonzero(under & (down > 0.03) & (mesh.vertex_normals @ way > 0.5))
        creases.append(under[np.argmin(down[under])])
    return creases


def smooth_underarms(hung, points, quads, influence, body, inner):
    """`hung` and `influence` with the cloth of a top under each arm made one smooth piece from sleeve to side, which
    folds and unfolds with the arm. Cloth that is hung with the arms down lies there crushed, and would come apart in
    slits once an arm is lifted. It is made anew up to `inner` metres from the crease, measured along the cloth before
    it was hung, `points`, and blended into the rest from there on. Also returns how much each vertex belongs to the
    crease, from 0 to 1."""
    count = len(points)
    edges = edges_of(quads)
    lengths = np.linalg.norm(points[edges[:, 0]] - points[edges[:, 1]], axis=1) + 1e-6
    graph = csr_matrix((lengths, edges.T), (count, count))
    away = dijkstra(graph, directed=False, indices=underarms(points, quads, body), min_only=True)
    rims = np.concatenate(rims_of(quads, count))
    anew = away < inner + UNDERARM_REACH
    anew[rims] = False
    anew, kept = np.flatnonzero(anew), np.flatnonzero(~anew)
    beside = averages(edges, count)
    bend = identity(count) - beside
    bend = (bend @ bend).tocsr()[anew]
    smooth = hung.copy()
    smooth[anew] = spsolve(bend[:, anew].tocsc(), -(bend[:, kept] @ hung[kept]))
    share = 1.0 - smoothstep(inner, inner + UNDERARM_REACH, away)[:, None]
    smooth = hung + (smooth - hung) * share
    tree, surface, normals = body.bare
    _, near = tree.query(smooth)
    height = ((smooth - surface[near]) * normals[near]).sum(axis=1, keepdims=True)
    smooth += ironed(np.maximum(UNDERARM_SKIN - height, 0.0) * normals[near] * share, beside, 1.0, 1.0) * share
    spread = 1.0 - smoothstep(inner + UNDERARM_SPREAD, inner + UNDERARM_REACH + UNDERARM_SPREAD, away)
    spread *= smoothstep(*BESIDE_HEM, dijkstra(graph, directed=False, indices=rims, min_only=True))
    for _ in range(UNDERARM_PASSES):
        influence = influence + (beside @ influence - influence) * 0.5 * spread[:, None]
    return smooth, influence / influence.sum(axis=1, keepdims=True), 1.0 - smoothstep(*CREASE, away)


def even(values, angles, waves):
    """`values` around a sleeve without all that changes faster than `waves` times a turn."""
    turns = angles[:, None] * np.arange(1, waves + 1)
    basis = np.concatenate([np.ones((len(angles), 1)), np.cos(turns), np.sin(turns)], axis=1)
    return basis @ np.linalg.lstsq(basis, values, rcond=None)[0]


def even_hems(hung, quads, influence, body):
    """`hung`, the cloth of a top at rest, with the hem of each short sleeve in one smooth line around the arm. Hanging
    leaves it lower under the arm than outside, of which `HEM_SLANT` remains."""
    beside = averages(edges_of(quads), len(hung))
    on_arms = body.on_arms(influence) > 0.5
    cuffs = held(hung, body, True) > 0.5
    tree, surface, normals = body.bare
    evened = hung.copy()
    for rim in rims_of(quads, len(hung)):
        if not on_arms[rim].all() or cuffs[rim].any():
            continue
        side = "L" if hung[rim, 0].mean() > 0.0 else "R"
        shoulder, elbow = (body.rest[body.joint(f"{bone}.{side}")] for bone in ("upperarm01", "lowerarm01"))
        along = (elbow - shoulder) / np.linalg.norm(elbow - shoulder)
        up = np.cross(along, [0.0, 0.0, 1.0])
        up /= np.linalg.norm(up)
        across = np.stack([up, np.cross(along, up)])
        off = evened - shoulder
        down, round_arm = off @ along, off @ across.T
        angles, radii = np.arctan2(round_arm[:, 1], round_arm[:, 0]), np.linalg.norm(round_arm, axis=1)
        rings = np.full(len(hung), HEM_RINGS)
        rings[rim] = 0
        for ring in range(1, HEM_RINGS):
            rings[(beside @ (rings == ring - 1) > 0) & (rings == HEM_RINGS)] = ring
        for ring in range(HEM_RINGS):
            share = 1.0 - ring / HEM_RINGS
            mine = np.flatnonzero(rings == ring)
            down[mine] += (even(down[mine], angles[mine], HEM_WAVES) - down[mine]) * share
            radii[mine] += (even(radii[mine], angles[mine], HEM_ROUND) - radii[mine]) * share
        around = np.stack([np.cos(angles), np.sin(angles)], axis=1)
        for ring in range(HEM_RINGS):
            mine = np.flatnonzero(rings == ring)
            places = shoulder + down[mine, None] * along + (around[mine] * radii[mine, None]) @ across
            _, near = tree.query(places)
            missing = HEM_ROOM - ((places - surface[near]) * normals[near]).sum(axis=1)
            missing = np.maximum(missing, 0.0)
            radii[mine] += np.maximum(even(missing, angles[mine], HEM_ROUND), missing) * (1.0 - ring / HEM_RINGS)
        sleeve = on_arms & (np.sign(hung[:, 0]) == np.sign(hung[rim, 0].mean()))
        order = np.argsort(angles[rim])
        hem = np.interp(angles, angles[rim][order], down[rim][order], period=2.0 * np.pi)
        lift = (hem - down[rim].mean()) * (HEM_SLANT - 1.0) * np.clip((down - HEM_FROM) / (hem - HEM_FROM), 0.0, 1.0)
        evened[sleeve] = (shoulder + (down + lift)[:, None] * along + (around * radii[:, None]) @ across)[sleeve]
    return evened


def collar_on_skin(hung, quads, influence, body):
    """`hung` with the cloth around the neck lifted out of the skin, on which it lies, fading out over the shoulders."""
    count = len(hung)
    edges = edges_of(quads)
    on_arms = body.on_arms(influence) > 0.5
    neck = max((rim for rim in rims_of(quads, count) if not on_arms[rim].any()), key=lambda rim: hung[rim, 1].max())
    lengths = np.linalg.norm(hung[edges[:, 0]] - hung[edges[:, 1]], axis=1) + 1e-6
    away = dijkstra(csr_matrix((lengths, edges.T), (count, count)), directed=False, indices=neck, min_only=True)
    share = 1.0 - smoothstep(*COLLAR_REACH, away)
    tree, surface, normals = body.bare
    _, near = tree.query(hung)
    sunk = np.maximum(COLLAR_SKIN - ((hung - surface[near]) * normals[near]).sum(axis=1), 0.0) * share
    beside = averages(edges, count)
    lift = sunk
    for _ in range(COLLAR_PASSES):
        lift = np.maximum(sunk, (lift + beside @ lift) * 0.5 * (share > 0.0))
    return hung + normals[near] * lift[:, None]


def waistband_on_skin(points, quads, body):
    """`points` with the cloth around the waist laid on the skin, fading out over the hips."""
    count = len(points)
    edges = edges_of(quads)
    rims = np.concatenate(rims_of(quads, count))
    waist = rims[points[rims, 1] > points[:, 1].max() - WAIST_RIM]
    lengths = np.linalg.norm(points[edges[:, 0]] - points[edges[:, 1]], axis=1) + 1e-6
    away = dijkstra(csr_matrix((lengths, edges.T), (count, count)), directed=False, indices=waist, min_only=True)
    share = 1.0 - smoothstep(*WAISTBAND_REACH, away)
    tree, surface, normals = body.bare
    _, near = tree.query(points)
    off = ((points - surface[near]) * normals[near]).sum(axis=1) - WAISTBAND_SKIN
    return points - normals[near] * (np.maximum(off, 0.0) * (1.0 - WAISTBAND_KEEPS) * share)[:, None]


def widened(points, skin, normals, holds):
    """How the widest cut of cloth moves its `points`, which lie over `skin` that faces along `normals`. The move is the
    mean of what each place around would do, so that it unfolds no creases and crosses no legs, and `holds` stay."""
    away = ((points - skin) * normals).sum(axis=1)
    moves = normals * (np.maximum(away, 0.0) * WIDER_SHARE + WIDER_BY)[:, None]
    tree = cKDTree(points)
    near = tree.sparse_distance_matrix(tree, WIDER_REACH * 3.0, output_type="coo_matrix")
    shares = csr_matrix((np.exp(-(near.data / WIDER_REACH) ** 2 / 2.0), (near.row, near.col)), near.shape)
    return shares @ moves / np.asarray(shares.sum(axis=1)) * (1.0 - holds)[:, None]


def one_hem(points, quads, influence, body):
    """`influence` with the cloth of a top around its lower hem following hips and thighs evenly. Bound to whatever is
    closest, the hem would rise in steps with each thigh and stay down between them."""
    count = len(points)
    edges = edges_of(quads)
    rims = np.concatenate(rims_of(quads, count))
    hips = body.rest[body.joint("upperleg01.L"), 1]
    low = rims[(points[rims, 1] < hips + HEM_LOOSE[1]) & (body.on_arms(influence)[rims] < 0.5)]
    if len(low) == 0:
        return influence
    lengths = np.linalg.norm(points[edges[:, 0]] - points[edges[:, 1]], axis=1) + 1e-6
    away = dijkstra(csr_matrix((lengths, edges.T), (count, count)), directed=False, indices=low, min_only=True)
    spread = (1.0 - smoothstep(*HEM_LOOSE, away))[:, None] * (body.on_arms(influence)[:, None] < 0.5)
    beside = averages(edges, count)
    for _ in range(HEM_PASSES):
        influence = influence + (beside @ influence - influence) * 0.5 * spread
    return influence / influence.sum(axis=1, keepdims=True)


def main_part(quads, count):
    """Which vertices belong to a part of the garment large enough to swing by itself."""
    pairs = np.concatenate([quads[:, [k, (k + 1) % 4]] for k in range(4)])
    _, part = connected_components(coo_matrix((np.ones(len(pairs)), pairs.T), (count, count)), directed=False)
    sizes = np.bincount(part)
    return sizes[part] > SMALL_PART * sizes.max()


def under_others(points, quads, count):
    """Which points belong to a part that mostly lies under the garment's other parts, such as the shirt of a jacket."""
    pairs = np.concatenate([quads[:, [k, (k + 1) % 4]] for k in range(4)])
    _, part = connected_components(coo_matrix((np.ones(len(pairs)), pairs.T), (count, count)), directed=False)
    outwards = points * [1.0, 0.0, 1.0]
    outwards /= np.maximum(np.linalg.norm(outwards, axis=1, keepdims=True), 1e-6)
    mesh = trimesh.Trimesh(points, np.concatenate([quads[:, [0, 1, 2]], quads[:, [0, 2, 3]]]), process=False)
    caster = trimesh.ray.ray_pyembree.RayMeshIntersector(mesh)
    triangle, ray, places = caster.intersects_id(points, outwards, return_locations=True, multiple_hits=True)
    other = part[quads[triangle % len(quads), 0]] != part[ray]
    under = np.zeros(count)
    under[ray[other & (np.linalg.norm(places - points[ray], axis=1) < LAYERS_APART)]] = 1.0
    return (np.bincount(part, under) / np.bincount(part))[part] > 0.5


class SwingNodes:
    """The nodes that swing a garment: `vertices` of its cage, `links` between neighbours, `triangles` over them, how
    far each may `swing`, and the nodes and `shares` each vertex of the cage follows. `ease` is how far from where the
    garment is held it starts to swing, and how far from there it swings freely. Cloth in `armpits`, where it lies in
    folds between arm and body, stays with them."""

    def __init__(self, points, quads, holds, swing, ease, armpits):
        count = len(points)
        main = np.flatnonzero(main_part(quads, count))
        edges = edges_of(quads)
        lengths = np.linalg.norm(points[edges[:, 0]] - points[edges[:, 1]], axis=1)
        layers = layer_pairs(points, quads, edges)
        apart = np.linalg.norm(points[layers[:, 0]] - points[layers[:, 1]], axis=1)
        graph = csr_matrix((np.concatenate([lengths, apart]) + 1e-6, np.concatenate([edges, layers]).T), (count, count))
        nodes = [main[np.argmax(points[main, 1])]]
        nearest = dijkstra(graph, directed=False, indices=nodes[0])
        while True:
            reach = np.where(np.isfinite(nearest[main]), nearest[main], 1e3)
            if reach.max() < NODE_SPACING and len(nodes) > NODE_NEIGHBOURS:
                break
            nodes.append(main[np.argmax(reach)])
            nearest = np.minimum(nearest, dijkstra(graph, directed=False, indices=nodes[-1]))
        self.vertices = np.array(nodes)
        far = dijkstra(graph, directed=False, indices=self.vertices).T
        lost = ~np.isfinite(far).any(axis=1)
        if lost.any():
            _, stand_in = cKDTree(points[main]).query(points[lost])
            far[lost] = far[main[stand_in]]
        far = np.where(np.isfinite(far), far, 1e3)
        order = np.argsort(far, axis=1)[:, : NODE_NEIGHBOURS + 1]
        near = np.take_along_axis(far, order, axis=1)
        shares = np.maximum(1.0 - near[:, :NODE_NEIGHBOURS] / np.maximum(near[:, NODE_NEIGHBOURS:], 1e-6), 1e-4) ** 2
        shares /= shares.sum(axis=1, keepdims=True)
        rows = np.repeat(np.arange(count), NODE_NEIGHBOURS)
        self.shares = csr_matrix((shares.ravel(), (rows, order[:, :NODE_NEIGHBOURS].ravel())), (count, len(nodes)))
        joined = np.concatenate([edges, layers])
        beside = csr_matrix((np.ones(len(joined)), joined.T), (count, count))
        beside = beside + beside.T + identity(count)
        beside = diags(1.0 / np.asarray(beside.sum(axis=1)).ravel()) @ beside
        for _ in range(SHARE_BLURS):
            self.shares = beside @ self.shares
        first, second = button_pairs(points, quads).T
        follows = np.arange(count)
        follows[second] = first
        self.shares = self.shares[follows]
        owner = order[:, 0]
        corners = owner[np.concatenate([quads[:, [0, 1, 2]], quads[:, [0, 2, 3]]])]
        whole = (corners[:, 0] != corners[:, 1]) & (corners[:, 1] != corners[:, 2]) & (corners[:, 2] != corners[:, 0])
        _, first = np.unique(np.sort(corners[whole], axis=1), axis=0, return_index=True)
        self.triangles = corners[whole][first]
        links = np.sort(owner[np.concatenate([edges, layers])], axis=1)
        self.links = np.unique(links[links[:, 0] != links[:, 1]], axis=0)
        fixed = np.flatnonzero(holds > 0.5)
        away = dijkstra(graph, directed=False, indices=fixed, min_only=True) if len(fixed) else np.full(count, 1.0)
        self.swing = swing * smoothstep(*ease, away[self.vertices])
        for armpit in armpits:
            self.swing *= smoothstep(*ARMPIT_CALM, np.linalg.norm(points[self.vertices] - armpit, axis=1))
