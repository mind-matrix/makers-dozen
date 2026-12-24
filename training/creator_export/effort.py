"""Works out how hard each muscle has to work in a clip.

The body is taken as a chain of the usual segments, each with its share of the weight. How they speed up, and gravity,
tell the force the floor gives back and the torque each joint needs. A muscle works as hard as the torque it is there for
takes, over the most that a strong person manages, and more so the faster it has to shorten.
"""

import numpy as np
from scipy.ndimage import gaussian_filter1d
from scipy.spatial.transform import Rotation

RATE = 30.0
GRAVITY = 9.81
WEIGHT = 78.0
"""What the body weighs for which `STRONGEST` are, in kilogrammes."""
SEGMENTS = {
    "head": ("neck03", None, (0.0, 0.10, 0.015), 0.081), "chest": ("spine01", None, (0.0, -0.06, 0.0), 0.216),
    "belly": ("spine04", None, (0.0, 0.06, 0.02), 0.139), "pelvis": ("root", None, (0.0, 0.0, 0.0), 0.142),
    "upperarm": ("upperarm01", "lowerarm01", 0.45, 0.027), "forearm": ("lowerarm01", "wrist", 0.43, 0.016),
    "hand": ("wrist", "finger3-1", 0.8, 0.006), "thigh": ("upperleg01", "lowerleg01", 0.42, 0.100),
    "shank": ("lowerleg01", "foot", 0.42, 0.0465), "foot": ("foot", "toe2-1", 0.5, 0.0145),
}
"""The parts of the body: the joint each hangs from; the joint it ends at, if it is part of a limb; how far along to it
its middle is, or where from the joint; and its share of the weight."""
STRONGEST = {
    "elbowFlexes": 75.0, "elbowStretches": 60.0, "armRises": 75.0, "armFalls": 110.0, "armCloses": 95.0,
    "armOpens": 65.0, "hipFlexes": 170.0, "hipStretches": 260.0, "kneeStretches": 240.0, "kneeFlexes": 120.0,
    "ankleStretches": 190.0, "ankleFlexes": 60.0, "trunkFlexes": 210.0, "trunkStretches": 320.0, "trunkTwists": 110.0,
    "trunkLeans": 220.0,
}
"""The torques, in newton metres, that take all a strong person has."""
FASTEST = 18.0
"""How fast, in radians a second, a joint turns when a muscle has nothing left to push with."""
SEEN = 0.5
"""The power of the share of its strength that tells how tense a muscle looks."""
SOLE_FROM_ANKLE = (-0.025, 0.175)
TOUCHES = 0.02
"""How high a sole is, in leg lengths, when it no longer bears any weight."""
CLOSED = 95.0
"""How far the middle joints of the fingers of a closed fist are bent, in degrees."""


class Body:
    """Someone of `WEIGHT` with the joints of the rig, moving."""

    def __init__(self, names, parents, rest, rotations, pelvis, ankles, speed, wraps):
        self.names, self.wraps = names, wraps
        used = 1 + max(index for index, name in enumerate(names) if "Flesh" not in name)
        self.turns, self.places = [None] * used, np.zeros((len(rotations), used, 3))
        self.leg = rest[names.index("upperleg01.L")][1] - rest[names.index("foot.L")][1]
        ahead = np.outer(np.arange(len(rotations)) / RATE * speed, [0.0, 0.0, 1.0])
        for joint in range(used):
            local, parent = Rotation.from_quat(rotations[:, joint]), parents[joint]
            if parent < 0:
                self.turns[joint] = local
                self.places[:, joint] = rest[joint] + (pelvis + ahead) * self.leg
                continue
            self.turns[joint] = self.turns[parent] * local
            self.places[:, joint] = self.places[:, parent] + self.turns[parent].apply(rest[joint] - rest[parent])
        self.masses, self.middles = {}, {}
        for name, (start, end, middle, share) in SEGMENTS.items():
            for side in ("",) if end is None else (".L", ".R"):
                at = self.at(start + side)
                self.masses[name + side] = share * WEIGHT
                self.middles[name + side] = (
                    at + self.turn(start).apply(middle) if end is None else at + (self.at(end + side) - at) * middle)
        self.pushes = {name: self.masses[name] * (self.speeding_up(place) + [0.0, GRAVITY, 0.0])
                       for name, place in self.middles.items()}
        self.floor(ankles)

    def at(self, name):
        return self.places[:, self.names.index(name)]

    def turn(self, name):
        return self.turns[self.names.index(name)]

    def speeding_up(self, places):
        """How fast `places` speed up. Those of a clip that repeats go on where they start, however far it has come."""
        if self.wraps:
            step = places[-1] - places[0]
            count = len(places) - 1
            places = np.concatenate([places[:-1] - step, places, places[1:] + step])
        smooth = gaussian_filter1d(places, 1.3, axis=0, mode="nearest")
        found = np.gradient(np.gradient(smooth, axis=0), axis=0) * RATE * RATE
        return found[count : count * 2 + 1] if self.wraps else found

    def floor(self, ankles):
        """Works out how hard the floor pushes each foot, and where."""
        whole = sum(self.pushes.values())
        down = np.maximum(whole[:, 1], 1.0)
        level = [0, 2]
        middle = sum(push[:, 1:2] * self.middles[name][:, level] - push[:, level] * self.middles[name][:, 1:2]
                     for name, push in self.pushes.items()) / down[:, None]
        bears = np.clip(1.0 - ankles[:, [1, 4]] / TOUCHES, 0.0, 1.0)
        spots, shares = [], []
        for side in (".L", ".R"):
            ahead = self.turn("foot" + side).apply([0.0, 0.0, 1.0])[:, level]
            ahead /= np.linalg.norm(ahead, axis=1, keepdims=True)
            ankle = self.at("foot" + side)[:, level]
            along = np.clip(((middle - ankle) * ahead).sum(axis=1), *SOLE_FROM_ANKLE)
            spots.append(ankle + ahead * along[:, None])
        between = spots[1] - spots[0]
        towards = np.clip(((middle - spots[0]) * between).sum(axis=1) / np.maximum((between**2).sum(axis=1), 1e-6), 0, 1)
        shares = np.stack([1.0 - towards, towards], axis=1) * bears + bears * 1e-3
        total = shares.sum(axis=1, keepdims=True)
        shares = np.where(total > 1e-6, shares / np.maximum(total, 1e-6), 0.0) * bears.max(axis=1, keepdims=True)
        ground = np.minimum(self.at("foot.L")[:, 1], self.at("foot.R")[:, 1]).min() - 0.07
        self.soles = {side: (np.insert(spot, 1, ground, axis=1), whole * share[:, None])
                      for side, spot, share in zip((".L", ".R"), spots, shares.T)}
        self.middle = sum(self.middles[name] * mass for name, mass in self.masses.items()) / WEIGHT

    def torque(self, joint, carried, stands_on=()):
        """What the muscles over `joint` have to turn the parts it carries by, in newton metres."""
        at = self.at(joint)
        total = sum(np.cross(self.middles[name] - at, self.pushes[name]) for name in carried)
        for side in stands_on:
            spot, push = self.soles[side]
            total = total - np.cross(spot - at, push)
        return total


    def needed(self, joint, against, carried, stands_on=()):
        """The torque over `joint` as `torque` has it, and how fast it turns against the joint `against`."""
        turns = self.turn(against).inv() * self.turn(joint)
        steps = np.concatenate([turns[1:].as_quat(), turns[-1:].as_quat()])
        rate = (Rotation.from_quat(steps) * turns.inv()).as_rotvec() * RATE
        return self.torque(joint, carried, stands_on), self.turn(against).apply(gaussian_filter1d(rate, 1.0, axis=0, mode="nearest"))


def work(needed, axis, onwards, back):
    """How much of its strength the muscle that turns a joint about `axis` spends, and how much the one that turns it
    back does."""
    torque, rate = ((vectors * axis).sum(axis=1) for vectors in needed)
    share = lambda sign, kind: np.clip(
        np.maximum(sign * torque / STRONGEST[kind], 0.0) + np.maximum(sign * rate / FASTEST, 0.0), 0.0, 1.0)
    return share(1.0, onwards), share(-1.0, back)


def arm_efforts(body, side):
    """How hard the muscles of an arm work, and those of the trunk that move it."""
    sign = 1.0 if side == ".L" else -1.0
    chest = body.turn("spine01")
    shoulder, elbow, wrist = (body.at(name + side) for name in ("upperarm01", "lowerarm01", "wrist"))
    upper, lower = elbow - shoulder, wrist - elbow
    unit = lambda vectors: vectors / np.maximum(np.linalg.norm(vectors, axis=1, keepdims=True), 1e-9)
    bends = unit(np.cross(upper, lower))
    at_elbow = body.needed("lowerarm01" + side, "upperarm02" + side, ("forearm" + side, "hand" + side))
    at_shoulder = body.needed("upperarm01" + side, "spine01", ("upperarm" + side, "forearm" + side, "hand" + side))
    up = chest.apply([0.0, 1.0, 0.0])
    curled = [2.0 * np.degrees(np.arccos(np.clip(np.abs((body.turn(f"finger{f}-1{side}").inv() * body.turn(f"finger{f}-2{side}")).as_quat()[:, 3]), 0, 1)))
              for f in range(2, 6)]
    grips = np.clip(np.mean(curled, axis=0) / CLOSED, 0.0, 1.0) ** 1.6
    raised, lowered = work(at_shoulder, unit(np.cross(upper, up)), "armRises", "armFalls")
    front, rear = work(at_shoulder, up * -sign, "armCloses", "armOpens")
    flexes, stretches = work(at_elbow, bends, "elbowFlexes", "elbowStretches")
    return {
        "biceps": flexes, "brachioradialis": np.maximum(flexes, 0.4 * grips), "triceps": stretches,
        "deltoid": np.maximum(raised, 0.6 * rear), "chest": np.maximum(front, 0.5 * lowered),
        "back": np.maximum(lowered, 0.5 * rear), "trapezius": np.maximum(0.7 * raised, 0.6 * rear),
        "shoulderBlade": np.maximum(rear, 0.5 * raised), "flexors": 0.75 * grips, "extensors": 0.45 * grips,
    }


def leg_efforts(body, side):
    carried = ("thigh" + side, "shank" + side, "foot" + side)
    across = body.turn("root").apply([1.0, 0.0, 0.0])
    hip_back, hip_forth = work(
        body.needed("upperleg01" + side, "root", carried, (side,)), across, "hipStretches", "hipFlexes")
    knee_bends, knee_stretches = work(
        body.needed("lowerleg01" + side, "upperleg02" + side, carried[1:], (side,)), across, "kneeFlexes", "kneeStretches")
    points, lifts = work(
        body.needed("foot" + side, "lowerleg02" + side, carried[2:], (side,)), across, "ankleStretches", "ankleFlexes")
    return {
        "quadriceps": np.maximum(knee_stretches, 0.5 * hip_forth),
        "hamstrings": np.maximum(knee_bends, 0.6 * hip_back), "calf": points, "shin": lifts,
    }


def trunk_efforts(body):
    carried = ["head", "chest", *(name + side for name in ("upperarm", "forearm", "hand") for side in (".L", ".R"))]
    needed = body.torque("spine04", carried), body.needed("spine01", "root", carried)[1]
    waist = body.turn("spine04")
    flexes, stretches = work(needed, waist.apply([1.0, 0.0, 0.0]), "trunkFlexes", "trunkStretches")
    twists = work(needed, waist.apply([0.0, -1.0, 0.0]), "trunkTwists", "trunkTwists")
    leans = work(needed, waist.apply([0.0, 0.0, -1.0]), "trunkLeans", "trunkLeans")
    return {
        name + side: effort for side, twist, lean in zip((".L", ".R"), twists, leans) for name, effort in (
            ("abdomen", np.maximum(flexes, 0.5 * np.maximum(*twists))),
            ("oblique", np.maximum(np.maximum(twist, lean), 0.6 * flexes)), ("spine", stretches))}


def efforts(body, muscles):
    """How tense each of `muscles` looks at every frame, from 0 to 1."""
    found = trunk_efforts(body)
    for side in (".L", ".R"):
        for name, effort in (arm_efforts(body, side) | leg_efforts(body, side)).items():
            found[name + side] = effort
    still = np.zeros(len(body.places))
    tense = np.stack([found.get(name, still) for name in muscles], axis=1) ** SEEN
    return np.clip(gaussian_filter1d(tense, 0.8, axis=0, mode="nearest"), 0.0, 1.0)
