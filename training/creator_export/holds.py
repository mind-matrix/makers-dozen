"""Where a body carries things, and how its hands close around them.

An attachment point is a place on the skin that a joint carries. Its axes are those of a thing that lies there: +Z away
from the body, +Y up the body, or towards the fingers on an arm. A grasp is how the fingers are held before they close
and how far they close when nothing is in the way, for each joint of the fingers.
"""

from dataclasses import dataclass

import numpy as np
from grasp import INTO_THE_PALM, JOINTS, OVER_THE_FINGERS, SIDE_BY_SIDE, Hand
from kit_body import unit
from scipy.spatial.transform import Rotation

UP, FRONT, OUT = np.eye(3)[[1, 2, 0]]
PALM = 0.8
"""How far from the wrist to the knuckles the middle of what a hand holds is."""
AROUND = 0.012
"""How far around an attachment point the skin counts, in metres."""
LAYER = 0.01
"""How far under the outermost skin around a point its own may be, in metres: more is another part of the body."""
SKIN = 16
"""How many points of the skin carry an attachment point."""
MIRRORED, MIDDLE = np.array([-1.0, 1.0, 1.0]), np.array([0.0, 1.0, 1.0])


@dataclass
class Point:
    """A place where things are carried: the joint that carries it, a place inside of the body, the way from there out
    through the skin, the way up, how far around it clothes are looked for and how far out the skin is at most, in
    metres."""

    joint: str
    inside: tuple
    way: tuple
    up: tuple
    clothes: float = 0.03
    reach: float = 0.3


TRUNK = {
    "back": Point("spine01", (0.0, 0.42, 0.0), (0, 0, -1), UP, 0.06),
    "lower-back": Point("root", (0.0, 0.13, 0.0), (0, 0, -1), UP, 0.04),
    "chest": Point("spine01", (0.0, 0.42, 0.0), (0, 0, 1), UP, 0.05),
    "belly": Point("spine03", (0.0, 0.17, 0.0), (0, 0, 1), UP, 0.08),
    "head": Point("head", (0.0, 0.72, 0.02), (0, 1, 0), FRONT, 0.0),
}
LEFT = {
    "hip": Point("root", (0.0, 0.11, 0.01), OUT, UP, 0.05),
    "thigh": Point("upperleg02", (0.13, -0.18, 0.03), OUT, UP, 0.04),
    "shoulder": Point("clavicle", (0.115, 0.455, 0.0), (0, 0, 1), UP, 0.025),
    "shoulder-top": Point("clavicle", (0.105, 0.45, -0.005), (0, 1, 0), FRONT, 0.03),
}
"""The points of the left side; the right side has their mirror images."""


def side_of(name):
    return "L" if name.startswith("left-") else "R"


class Carried:
    """The attachment points of a `KitBody`, by name: their joints, places and axes, and the skin that carries them."""

    def __init__(self, body):
        self.body = body
        found = {}
        for side in "LR":
            word = {"L": "left", "R": "right"}[side]
            found |= {f"{word}-{name}": spec for name, spec in self._arm(side).items()}
            turn = np.ones(3) if side == "L" else MIRRORED
            for name, point in LEFT.items():
                spot, way = np.array(point.inside) * turn, np.array(point.way) * turn
                found[f"{word}-{name}"] = Point(self._joint(point.joint, side), spot, way, point.up, point.clothes)
        self.points = found | TRUNK
        self.names = list(self.points)
        self.skin, self.shares, self.places, self.axes = [], [], [], []
        for name in self.names:
            self._settle(self.points[name])

    def _joint(self, name, side):
        return f"{name}.{side}" if f"{name}.{side}" in self.body.names else name

    def _arm(self, side):
        """The points of a hand and forearm, whose axes follow the arm."""
        at = lambda name: self.body.rest[self.body.names.index(f"{name}.{side}")]
        wrist, knuckle, elbow = at("wrist"), at("finger3-1"), at("lowerarm01")
        fingers = unit(knuckle - wrist)
        across = at("finger2-1") - at("finger5-1")
        palm = unit(np.cross(across, fingers)) * (1.0 if side == "R" else -1.0)
        along = unit(wrist - elbow)
        back = unit(-palm + along * (palm @ along))
        return {
            "palm": Point(f"wrist.{side}", wrist + (knuckle - wrist) * PALM, palm, fingers, 0.012, 0.08),
            "wrist": Point(f"lowerarm02.{side}", wrist - along * 0.022, back, along, 0.012, 0.08),
            "forearm": Point(f"lowerarm01.{side}", elbow + (wrist - elbow) * 0.55, back, along, 0.03, 0.08),
        }

    def _settle(self, point):
        """Finds the skin that `point` lies on."""
        cage, way = self.body.cage, unit(np.array(point.way, dtype=float))
        off = cage - np.array(point.inside)
        along = off @ way
        beside = np.linalg.norm(off - along[:, None] * way, axis=1)
        outside = (along > 0.0) & (along < point.reach) & (self.body.cage_normals @ way > 0.2)
        around = next(size for size in AROUND * np.arange(1, 6) if (outside & (beside < size)).sum() >= 3)
        outermost = along > along[outside & (beside < around)].max() - LAYER
        top = np.where(outside & outermost, beside, np.inf).argmin()
        middle = cage[top] * (MIDDLE if point.inside[0] == 0.0 and way[0] == 0.0 else 1.0)
        distance = np.linalg.norm(cage - middle, axis=1)
        distance[self.body.cage_normals @ way < 0.2] = np.inf
        skin = np.argsort(distance)[:SKIN]
        shares = np.exp(-((distance[skin] / AROUND) ** 2))
        self.skin.append(skin)
        self.shares.append(shares / shares.sum())
        self.places.append(self.shares[-1] @ cage[skin])
        up = np.array(point.up, dtype=float)
        up = unit(up - way * (up @ way))
        self.axes.append(np.stack([np.cross(up, way), up, way], axis=1))

    def frame(self, name):
        """The joint of a point, where it is on the body at rest, and the rotation of its axes."""
        at = self.names.index(name)
        return self.points[name].joint, self.places[at], Rotation.from_matrix(self.axes[at])


FIST = {2: ((80, 0, -14), 98, 50), 3: ((82, 0, 0), 100, 55), 4: ((82, 0, 8), 100, 55), 5: ((78, 0, 18), 98, 55)}
LOOSE = {2: ((8, 0, -8), 14, 8), 3: ((11, 0, 0), 19, 11), 4: ((14, 0, 4), 23, 13), 5: ((17, 0, 13), 25, 15)}
STRAIGHT = {2: ((2, 0, -5), 4, 2), 3: ((3, 0, 0), 5, 3), 4: ((4, 0, 3), 6, 3), 5: ((5, 0, 9), 7, 4)}
HOOKED = {2: ((20, 0, -8), 34, 18), 3: ((22, 0, 0), 36, 18), 4: ((24, 0, 4), 38, 20), 5: ((24, 0, 12), 40, 20)}
PRESSED = {2: ((30, 0, -5), 28, 16), 3: ((32, 0, 0), 30, 18), 4: ((34, 0, 3), 30, 18), 5: ((34, 0, 9), 30, 18)}
THUMB_OVER = ((7, 23, -17), (47, 16, 34), (45, 20, 12))
THUMB_ASIDE = ((0, 0, 0), (2, 0, 0), (3, 0, 0))
THUMB_LOOSE = ((6, 4, -3), (10, 0, 3), (10, 0, 0))
THUMB_READY = ((4, 14, -12), (8, 6, 12), (8, 0, 0))

GRASPS = {
    "relaxed": ((THUMB_LOOSE, LOOSE), (THUMB_LOOSE, LOOSE)),
    "open": ((THUMB_ASIDE, STRAIGHT), (THUMB_ASIDE, STRAIGHT)),
    "fist": ((THUMB_OVER, FIST), (THUMB_OVER, FIST)),
    "handle": ((THUMB_READY, HOOKED), (THUMB_OVER, FIST)),
    "trigger": (
        (THUMB_READY, HOOKED | {2: ((14, 0, -4), 8, 6)}),
        (THUMB_OVER, FIST | {2: ((30, 0, -6), 44, 26)}),
    ),
    "flat": ((THUMB_ASIDE, STRAIGHT), (((12, 10, -8), (20, 4, 8), (20, 0, 0)), PRESSED)),
    "pinch": (
        (THUMB_READY, LOOSE | {2: ((30, 0, -6), 24, 12)}),
        (((8, 20, -14), (30, 10, 20), (28, 6, 6)), HOOKED | {2: ((58, 0, -10), 50, 30)}),
    ),
}
"""How the fingers are before and after they close, by the grasp: the bend, twist and lean of the thumb's joints, and of
the first joint of every other finger with how far the next two are bent, in degrees."""
TOUCHING = {"fist": SIDE_BY_SIDE + INTO_THE_PALM + OVER_THE_FINGERS}


def by_joint(thumb, fingers):
    """The bend, twist and lean of every joint of the fingers, by its name."""
    pose = {f"finger1-{joint}": np.array(ways, dtype=float) for joint, ways in enumerate(thumb, 1)}
    for finger, (first, *others) in fingers.items():
        pose[f"finger{finger}-1"] = np.array(first, dtype=float)
        pose |= {f"finger{finger}-{joint}": np.array([bend, 0.0, 0.0]) for joint, bend in enumerate(others, 2)}
    return pose


class Grasps:
    """How both hands of a `KitBody` hold things."""

    def __init__(self, body, limits):
        self.limits, self.body = limits, body
        self.hand = Hand(limits, body.names, body.skin_points, body.influence)
        self.poses = {}

    def pose(self, name, is_closed):
        """The bend, twist and lean of every joint of the fingers in the grasp `name`, in degrees."""
        if (name, is_closed) not in self.poses:
            goal, thumb_holds = by_joint(*GRASPS[name][int(is_closed)]), 0.6 if name == "fist" else 1.0
            self.poses[name, is_closed] = self.hand.solve(goal, TOUCHING.get(name, []), thumb_holds)
        return self.poses[name, is_closed]

    def turns(self, name, is_closed, side):
        """The turn of every joint of the fingers of `side` relative to the joint before it, in the order of
        `JOINTS`."""
        pose, mirrored = self.pose(name, is_closed), np.array([1.0, -1.0, -1.0] if side == "R" else [1.0] * 3)
        index = lambda joint: self.limits.joints.index(self.body.names.index(f"{joint}.{side}"))
        return [self.limits.turns(index(joint), np.radians(pose[joint] * mirrored)[None])[0] for joint in JOINTS]
