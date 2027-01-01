"""What makes a motion look wrong, measured on the skeleton of the network. Lengths are in metres, angles in degrees."""

import numpy as np

from steps import RATE

SIDES = ("Left", "Right")
LEG = ("Leg", "Shin", "Foot", "ToeBase")
LEG_PARTS = (("Leg", "Shin"), ("Shin", "Foot"), ("Foot", "ToeBase"))
THICKNESS = ((0.085, 0.06), (0.06, 0.045), (0.05, 0.05))
"""The radius of each part of a leg where it begins and where it ends."""
POINTS = 6
"""At how many points along each part of a leg it is looked whether the other leg is there."""
SHARED = 3
"""How many points at the top of both legs may be in each other."""
COUNTED = {
    "Hips": 2.0,
    "Spine1": 1.0,
    "Spine2": 1.0,
    "Chest": 2.0,
    "Neck1": 0.7,
    "Neck2": 0.7,
    "Shoulder": 0.5,
    "Arm": 1.0,
    "ForeArm": 1.0,
    "Leg": 1.5,
    "Shin": 1.5,
    "Foot": 1.0,
}
"""How much a joint counts when poses are compared and jolts are measured."""
CLEARS = (("Leg", "Shin", 0.25, 0.09), ("Leg", "Shin", 0.6, 0.075), ("Leg", "Shin", 1.0, 0.06)) + (
    ("Shin", "Foot", 0.25, 0.09),
    ("Shin", "Foot", 0.6, 0.075),
    ("Shin", "Foot", 1.0, 0.06),
    ("Foot", "ToeBase", 0.25, 0.09),
    ("Foot", "ToeBase", 0.6, 0.075),
    ("Foot", "ToeBase", 1.0, 0.06),
)
"""Points that stay out of an obstacle: between which joints, how far along, and by how much."""
TRUNK_CLEARS = {"Head": 0.13, "Chest": 0.10, "Hips": 0.10}


def counted(skeleton):
    """The joints that count and by how much, which sums up to 1."""
    found = {}
    for joint, name in enumerate(skeleton.names):
        weight = COUNTED.get(name.removeprefix("Left").removeprefix("Right"))
        if weight is not None:
            found[joint] = weight
    weights = np.array(list(found.values()))
    return np.array(list(found)), weights / weights.sum()


def unlike(skeleton, first, second):
    """By how much the joints of two poses differ, on average."""
    joints, weights = counted(skeleton)
    cosines = 0.5 * (np.einsum("jab,jab->j", first[joints], second[joints]) - 1.0)
    return float(np.degrees(np.arccos(np.clip(cosines, -1.0, 1.0))) @ weights)


def angle_between(first, second):
    cosine = (first * second).sum(axis=-1) / np.linalg.norm(first, axis=-1) / np.linalg.norm(second, axis=-1)
    return np.degrees(np.arccos(np.clip(cosine, -1.0, 1.0)))


class Watched:
    """`poses` on `skeleton` with what can be seen of them, frame by frame."""

    def __init__(self, skeleton, poses):
        self.skeleton, self.poses = skeleton, poses
        self.places = skeleton.places(poses.turns, poses.hips)

    def both(self, name):
        """Where the joint `name` of the left and of the right side is."""
        return self.places[:, [self.skeleton.at(side + name) for side in SIDES]]

    def crossing(self):
        """How deep the legs are in each other."""
        along = np.linspace(0.0, 1.0, POINTS)[None, :, None]
        legs = []
        for side in SIDES:
            joints = [self.places[:, self.skeleton.at(side + name)][:, None] for name in LEG]
            legs.append(np.concatenate([a * (1.0 - along) + b * along for a, b in zip(joints, joints[1:])], axis=1))
        radii = np.concatenate([np.linspace(*ends, POINTS) for ends in THICKNESS])[SHARED:]
        left, right = (leg[:, SHARED:] for leg in legs)
        apart = np.linalg.norm(left[:, :, None] - right[:, None], axis=3)
        return np.clip(radii[:, None] + radii[None] - apart, 0.0, None).max(axis=(1, 2))

    def knees(self):
        """How far both knees are bent."""
        hips, knees, ankles = (self.both(name) for name in LEG[:3])
        return angle_between(knees - hips, ankles - knees)

    def thighs(self):
        """How far both thighs are bent up from the hips."""
        down = self.both("Shin") - self.both("Leg")
        own = np.einsum("fba,fsb->fsa", self.poses.turns[:, 0], down)
        return np.degrees(np.arctan2(own[..., 2], -own[..., 1]))

    def jolts(self):
        """How fast the speed of each joint that counts changes, in metres a second squared."""
        joints, _ = counted(self.skeleton)
        return np.linalg.norm(np.diff(self.places[:, joints], n=2, axis=0), axis=2) * RATE**2

    def inside(self, top, front, back=np.inf):
        """How deep legs, trunk and head are in an obstacle as high as `top`, from `front` to `back` along z: the sum
        over all of them by frame, and the deepest of all."""
        points = [(self.both(b) * share + self.both(a) * (1.0 - share), radius) for a, b, share, radius in CLEARS]
        points += [(self.places[:, [self.skeleton.at(name)]], radius) for name, radius in TRUNK_CLEARS.items()]
        depths = []
        for place, radius in points:
            level = np.minimum(place[..., 2] - front, back - place[..., 2]) + radius
            depths.append(np.clip(np.minimum(top + radius - place[..., 1], level), 0.0, None))
        depths = np.concatenate(depths, axis=1)
        return depths.sum(axis=1), float(depths.max())
