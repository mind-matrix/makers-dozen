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
from scipy.spatial import cKDTree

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
SPAN_REACH = 0.08
WAIST_REACH = 0.03
WAIST_ROWS = 28
WAIST_COLUMNS = 13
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


def rotations_of(turns):
    x, y, z, w = turns[:, 0], turns[:, 1], turns[:, 2], turns[:, 3]
    return np.stack([
        np.stack([1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], axis=1),
        np.stack([2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)], axis=1),
        np.stack([2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)], axis=1),
    ], axis=1)


class StandingBody:
    """The default body as the first frame of the resting clip holds it."""

    def __init__(self, body, motion, surface, normals):
        self.names = bytes(body["joints"].ravel()).decode().strip("\0").split("\n")
        self.rest = body["jointTemplate"].astype(np.float64)
        parents = body["jointParents"].ravel()
        turns = np.tile([0.0, 0.0, 0.0, 1.0], (len(parents), 1))
        turns[motion["joints"].ravel()] = motion["idleTurns"][0].reshape(-1, 4)
        turns /= np.linalg.norm(turns, axis=1, keepdims=True)
        local = rotations_of(turns)
        self.turns = np.empty_like(local)
        self.places = np.empty((len(parents), 3))
        for joint, parent in enumerate(parents):
            if parent < 0:
                self.turns[joint], self.places[joint] = local[joint], self.rest[joint]
                continue
            self.turns[joint] = self.turns[parent] @ local[joint]
            self.places[joint] = self.places[parent] + self.turns[parent] @ (self.rest[joint] - self.rest[parent])
        self.moves = self.places - np.einsum("jab,jb->ja", self.turns, self.rest)
        influence = np.zeros((len(surface), len(parents)))
        np.add.at(influence, (np.arange(len(surface))[:, None], body["surfaceJoints"].astype(int)),
                  body["surfaceWeights"] / 255.0)
        turns, moves = self.skin(influence)
        self.surface = np.einsum("vab,vb->va", turns, surface) + moves
        self.normals = np.einsum("vab,vb->va", turns, normals)
        self.normals /= np.maximum(np.linalg.norm(self.normals, axis=1, keepdims=True), 1e-9)
        arms = [self.joint(f"{bone}.{side}") for side in "LR" for bone in LIMBS["arm"][0][3:]]
        wrists = [self.joint(f"wrist.{side}") for side in "LR"]
        hands = [joint for joint in range(len(parents)) if self.above(joint, parents) & set(wrists)]
        bare = influence[:, sorted(set(arms + hands))].sum(axis=1) < 0.05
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

    def on_arms(self, influence):
        """How much of `influence` the joints of the arms have, from the shoulder on."""
        return influence[:, [self.joint(f"{bone}.{side}") for side in "LR" for bone in LIMBS["arm"][0][1:]]].sum(axis=1)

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


def button_pairs(points, quads):
    """Pairs of points on the two edges of an opening that is closed, such as the front of a shirt."""
    sides = np.sort(np.concatenate([quads[:, [k, (k + 1) % 4]] for k in range(4)]), axis=1)
    sides, uses = np.unique(sides[sides[:, 0] != sides[:, 1]], axis=0, return_counts=True)
    rim = np.unique(sides[uses == 1])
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
        share = influence[:, [body.joint(f"{bone}.{side}") for bone in bones]].sum(axis=1)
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
            if reach.max() < NODE_SPACING:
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
