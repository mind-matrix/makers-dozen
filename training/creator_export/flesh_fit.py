"""Fits skin weights to what simulated flesh does.

Skin that blends the turns of its joints cannot do what flesh does, however well it is weighted. So joints that only
carry flesh are added around the shoulders, hips, elbows and knees. They are placed where they help most, and what each
does is a small polynomial in how the joints beside it are turned.
"""

import dataclasses

import numpy as np
from scipy.cluster.vq import kmeans2
from scipy.sparse import coo_matrix, diags
from scipy.spatial.transform import Rotation

INFLUENCES = 8
CANDIDATES = 10
ROUNDS = 14
SMOOTHNESS = 30.0
"""How much more the difference between the errors of neighbours counts than the errors. It shows as bumps."""
LIKE_NEIGHBOURS = 3e-6
RIDGE = 1e-2
MIRROR = np.array([-1.0, 1.0, 1.0])
TURNS_MIRRORED = np.outer(MIRROR, MIRROR)
SEED = 2


@dataclasses.dataclass(frozen=True)
class Region:
    """Where joints for the flesh are added on the left: how many within `reach` of the joint `centre`. They move with
    `parent`, and beyond that as each first joint of `drivers` is turned against the second."""

    name: str
    centre: str
    reach: float
    count: int
    parent: str
    drivers: tuple


REGIONS = (
    Region("shoulderFlesh", "upperarm01.L", 0.19, 5, "spine01", (("upperarm02.L", "spine01"), ("clavicle.L", "spine01"))),
    Region("hipFlesh", "upperleg01.L", 0.22, 5, "root", (("upperleg02.L", "root"), ("spine03", "root"))),
    Region("elbowFlesh", "lowerarm01.L", 0.09, 2, "upperarm02.L", (("lowerarm01.L", "upperarm02.L"),)),
    Region("kneeFlesh", "lowerleg01.L", 0.12, 2, "upperleg02.L", (("lowerleg01.L", "upperleg02.L"),)),
)


def other_side(name):
    return name[:-1] + {"L": "R", "R": "L"}[name[-1]] if name.endswith((".L", ".R")) else name


@dataclasses.dataclass
class FleshJoint:
    """A joint that carries flesh. At rest it is at `place`; `shares` are how much of each cage vertex that is."""

    name: str
    parent: int
    drivers: tuple
    place: np.ndarray
    shares: np.ndarray = None
    coefficients: np.ndarray = None

    def terms(self):
        """How many terms its polynomial has."""
        ways = 3 * len(self.drivers)
        return ways + ways * (ways + 1) // 2

    def drive(self, turns):
        """What its polynomial is of, for the turns of all joints in each pose."""
        ways = []
        for joint, against in self.drivers:
            relative = Rotation.from_matrix(np.einsum("pba,pbc->pac", turns[:, against], turns[:, joint])).as_quat()
            ways.append(relative[:, :3] * np.where(relative[:, 3:] < 0.0, -1.0, 1.0))
        ways = np.concatenate(ways, axis=1)
        return np.concatenate([ways] + [ways[:, [at]] * ways[:, at:] for at in range(ways.shape[1])], axis=1)

    def fit(self, turns, moves, wanted_turns, wanted_moves):
        """Finds the polynomial for how the joint should take points at rest."""
        parent_turns, parent_moves = turns[:, self.parent], moves[:, self.parent]
        own = np.einsum("pba,pbc->pac", parent_turns, wanted_turns)
        at = np.einsum("pab,b->pa", wanted_turns, self.place) + wanted_moves
        shift = np.einsum("pba,pb->pa", parent_turns, at - parent_moves) - self.place
        given = self.drive(turns)
        wanted = np.concatenate([Rotation.from_matrix(own).as_rotvec(), shift], axis=1)
        self.coefficients = np.linalg.solve(given.T @ given + RIDGE * np.eye(given.shape[1]), given.T @ wanted)

    def posed(self, turns, moves):
        """Where the joint takes points at rest: a turn and then a move, in each pose."""
        does = self.drive(turns) @ self.coefficients
        own = turns[:, self.parent] @ Rotation.from_rotvec(does[:, :3]).as_matrix()
        at = np.einsum("pab,pb->pa", turns[:, self.parent], self.place + does[:, 3:]) + moves[:, self.parent]
        return own, at - np.einsum("pab,b->pa", own, self.place)


def on_simplex(matrix, vector, start, steps):
    """The weights that are least for `w matrix w / 2 - vector w`, none below 0 and together 1, for each row."""
    steepest = np.abs(matrix).sum(axis=2).max(axis=1)[:, None]
    weights, ahead, pace = start, start, 1.0
    count = np.arange(1, start.shape[1] + 1)
    for _ in range(steps):
        aim = ahead - (np.einsum("vab,vb->va", matrix, ahead) - vector) / steepest
        falling = -np.sort(-aim, axis=1)
        excess = np.cumsum(falling, axis=1) - 1.0
        kept = (falling - excess / count > 0).sum(axis=1)
        found = np.maximum(aim - (excess[np.arange(len(aim)), kept - 1] / kept)[:, None], 0.0)
        next_pace = (1.0 + np.sqrt(1.0 + 4.0 * pace * pace)) / 2.0
        ahead = found + (pace - 1.0) / next_pace * (found - weights)
        weights, pace = found, next_pace
    return weights


def closest_rigid(shares, rest, posed):
    """The turn and the move that take `rest` closest to `posed` in each pose, with points weighted by `shares`."""
    shares = shares / shares.sum()
    middle, middles = shares @ rest, np.einsum("v,pva->pa", shares, posed)
    left, _, right = np.linalg.svd(np.einsum("v,pva,vb->pab", shares, posed - middles[:, None], rest - middle))
    left[:, :, 2] *= np.sign(np.linalg.det(left @ right))[:, None]
    turns = left @ right
    return turns, middles - turns @ middle


def spread_over(faces, count):
    """The matrix that takes each vertex to the mean of its neighbours."""
    edges = np.concatenate([faces[:, [0, 1]], faces[:, [1, 2]], faces[:, [2, 0]]])
    edges = np.unique(np.sort(edges[edges[:, 0] != edges[:, 1]], axis=1), axis=0)
    rows, columns = np.concatenate([edges, edges[:, ::-1]]).T
    beside = coo_matrix((np.ones(len(rows)), (rows, columns)), (count, count)).tocsr()
    return diags(1.0 / np.maximum(np.asarray(beside.sum(axis=1)).ravel(), 1.0)) @ beside


class FleshFit:
    """The skin over the poses, and the weights and joints found for it so far. Everything is found on the left and
    mirrored; for that the poses come with their mirror images after them."""

    def __init__(self, skeleton, surface, faces, weights, soft, mirrored_vertices, turns, moves, skin):
        self.names, self.surface, self.mirrored_vertices = skeleton.names, surface, mirrored_vertices
        mirrored_joints = [skeleton.index(other_side(name)) for name in skeleton.names]
        self.turns = np.concatenate([turns, turns[:, mirrored_joints] * TURNS_MIRRORED])
        self.moves = np.concatenate([moves, moves[:, mirrored_joints] * MIRROR])
        self.skin = np.concatenate([skin, skin[:, mirrored_vertices] * MIRROR]).astype(np.float32)
        self.beside = spread_over(faces, len(surface))
        self.half = np.flatnonzero(soft & (surface[:, 0] > -1e-6))
        self.mirrored_joints = np.array(mirrored_joints)
        self.joints, self.weights = [], weights
        self._place_joints(skeleton, soft)

    def _place_joints(self, skeleton, soft):
        """Adds the joints of each region where the painted weights are furthest off."""
        error = np.zeros(len(self.surface))
        for pose in range(0, len(self.skin), 4):
            error += ((self._blended(self.weights, pose) - self.skin[pose]) ** 2).sum(axis=1)
        generator = np.random.default_rng(SEED)
        flesh_turns, flesh_moves, closeness = [], [], []
        for region in REGIONS:
            away = np.linalg.norm(self.surface - skeleton.at(region.centre), axis=1)
            near = np.flatnonzero(soft & (away < region.reach) & (self.surface[:, 0] > -0.005))
            picked = generator.choice(near, 4000, p=error[near] / error[near].sum())
            places, _ = kmeans2(self.surface[picked], region.count, seed=SEED, minit="++")
            for at, place in enumerate(places):
                for side, mirror in (("L", 1.0), ("R", MIRROR)):
                    turned = (lambda name: name) if side == "L" else other_side
                    drivers = tuple(tuple(skeleton.index(turned(name)) for name in pair) for pair in region.drivers)
                    self.joints.append(FleshJoint(f"{region.name}{at + 1}.{side}", skeleton.index(turned(region.parent)),
                                                  drivers, place * mirror))
                    shares = np.exp(-(np.linalg.norm(self.surface - place * mirror, axis=1) / 0.03) ** 2) * soft
                    around = np.flatnonzero(shares > 0.02)
                    found = closest_rigid(shares[around], self.surface[around], self.skin[:, around])
                    flesh_turns.append(found[0])
                    flesh_moves.append(found[1])
                    closeness.append(np.exp(-(np.linalg.norm(self.surface - place * mirror, axis=1) / 0.055) ** 2))
        self.flesh_turns, self.flesh_moves = np.stack(flesh_turns, axis=1), np.stack(flesh_moves, axis=1)
        self.mirrored_joints = np.concatenate([
            self.mirrored_joints, len(self.names) + (np.arange(len(self.joints)) ^ 1)])
        self.weights = np.concatenate([self.weights, np.zeros((len(self.surface), len(self.joints)))], axis=1)
        spread = self.weights.copy()
        spread[:, len(self.names) :] = 0.9 * np.stack(closeness, axis=1)
        for _ in range(12):
            spread[:, : len(self.names)] = self.beside @ spread[:, : len(self.names)]
        order = np.argsort(-spread[self.half], axis=1)[:, :CANDIDATES]
        self._set(order, np.take_along_axis(spread[self.half], order, axis=1))

    def _set(self, order, shares):
        """Takes the weights of the left half, `shares` of the joints `order`, for both halves."""
        half = np.zeros((len(self.half), self.weights.shape[1]))
        np.put_along_axis(half, order, shares / shares.sum(axis=1, keepdims=True), axis=1)
        self.weights[self.half] = half
        self.weights[self.mirrored_vertices[self.half]] = half[:, self.mirrored_joints]

    def _all(self):
        return (np.concatenate([self.turns, self.flesh_turns], axis=1),
                np.concatenate([self.moves, self.flesh_moves], axis=1))

    def _blended(self, weights, pose):
        turns, moves = self._all() if weights.shape[1] > len(self.names) else (self.turns, self.moves)
        return (np.einsum("vj,vja->va", weights, np.einsum("jab,vb->vja", turns[pose], self.surface))
                + weights @ moves[pose])

    def find_weights(self, order, passes, smoothness):
        """Finds the weights of the joints `order` for each vertex of the left half."""
        turns, moves = self._all()
        carried = np.empty((len(self.half), order.shape[1], len(self.skin), 3), dtype=np.float32)
        for at in range(0, len(self.half), 2000):
            some = slice(at, at + 2000)
            carried[some] = np.moveaxis(
                np.einsum("pvkab,vb->pvka", turns[:, order[some]], self.surface[self.half[some]])
                + moves[:, order[some]], 0, 2)
        carried = carried.reshape(len(self.half), order.shape[1], -1)
        wanted = self.skin[:, self.half].transpose(1, 0, 2).reshape(len(self.half), -1)
        poses = len(self.skin)
        among = (carried @ carried.transpose(0, 2, 1)).astype(np.float64) / poses
        towards = (carried @ wanted[..., None])[..., 0].astype(np.float64) / poses
        beside = self.beside[self.half]
        inside = beside[:, self.half]
        inside = (diags(1.0 / np.maximum(np.asarray(inside.sum(axis=1)).ravel(), 1e-6)) @ inside).astype(np.float32)
        tied = (1.0 + smoothness) * among + LIKE_NEIGHBOURS * np.eye(order.shape[1])
        for _ in range(passes):
            shares = np.take_along_axis(self.weights[self.half], order, axis=1)
            shares /= np.maximum(shares.sum(axis=1, keepdims=True), 1e-9)
            aim = towards + LIKE_NEIGHBOURS * np.take_along_axis(beside @ self.weights, order, axis=1)
            if smoothness > 0.0:
                error = wanted - (shares[:, None].astype(np.float32) @ carried)[:, 0]
                aim += smoothness * (carried @ (wanted - inside @ error)[..., None])[..., 0].astype(np.float64) / poses
            self._set(order, on_simplex(tied, aim, shares, 40))

    def move_joints(self):
        """Moves each joint that carries flesh to where it leaves the least error."""
        turns, moves = self._all()
        half = len(self.skin) // 2
        for at in range(0, len(self.joints), 2):
            own = len(self.names) + at
            around = np.flatnonzero(self.weights[:, own] > 0.03)
            if len(around) < 30:
                continue
            share, others = self.weights[around, own], self.weights[around].copy()
            others[:, own] = 0.0
            used = np.flatnonzero(others.sum(axis=0) > 1e-6)
            blend = np.einsum("vj,pjab->pvab", others[:, used], turns[:, used])
            left = (self.skin[:, around] - np.einsum("pvab,vb->pva", blend, self.surface[around])
                    - np.einsum("vj,pja->pva", others[:, used], moves[:, used]))
            found, moved = closest_rigid(share**2, self.surface[around], left / share[None, :, None])
            self.flesh_turns[:, at], self.flesh_moves[:, at] = found, moved
            self.flesh_turns[:, at + 1] = np.concatenate([found[half:], found[:half]]) * TURNS_MIRRORED
            self.flesh_moves[:, at + 1] = np.concatenate([moved[half:], moved[:half]]) * MIRROR

    def strongest(self, count, smoothings=10):
        """The joints that matter most around each vertex of the left half."""
        spread = self.weights.copy()
        for _ in range(smoothings):
            spread = 0.5 * spread + 0.5 * (self.beside @ spread)
        return np.argsort(-spread[self.half], axis=1)[:, :count]

    def drive_joints(self, stencils):
        """Ties each joint that carries flesh to the cage vertices it moves, and lets its polynomial move it."""
        for at, joint in enumerate(self.joints):
            shares = self.weights[:, len(self.names) + at]
            joint.shares = np.asarray(stencils.T @ (shares / shares.sum())).ravel()
            joint.place = shares @ self.surface / shares.sum()
            joint.fit(self.turns, self.moves, self.flesh_turns[:, at], self.flesh_moves[:, at])
            self.flesh_turns[:, at], self.flesh_moves[:, at] = joint.posed(self.turns, self.moves)

    def run(self, stencils):
        """Finds the joints and the weights, no more than `INFLUENCES` a vertex."""
        for _ in range(ROUNDS):
            self.find_weights(self.strongest(CANDIDATES, 1), 3, 0.0)
            self.move_joints()
        self.drive_joints(stencils)
        self.find_weights(self.strongest(INFLUENCES), 14, SMOOTHNESS)

    def errors(self, weights):
        """How far the skin is off the flesh, in millimetres: the root of the mean square, and the most."""
        off = np.array([np.linalg.norm(self._blended(weights, pose) - self.skin[pose], axis=1)[self.half]
                        for pose in range(0, len(self.skin), 8)])
        return np.sqrt((off**2).mean()) * 1e3, off.max() * 1e3
