"""The default body's joints as the recorded clips hold them."""

import numpy as np

from flesh_fit import FleshJoint

LONGEST_REACH = 0.9985
"""How much of its length a leg reaches at most."""


def rotations_of(turns):
    """The rotation matrices of unit quaternions with x, y, z before w."""
    x, y, z, w = np.moveaxis(turns, -1, 0)
    return np.stack([
        np.stack([1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], axis=1),
        np.stack([2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)], axis=1),
        np.stack([2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)], axis=1),
    ], axis=1)


def flesh_joints(body):
    """The joints of `body` that only carry flesh. They are its last ones."""
    rest, parents = body["jointTemplate"].astype(np.float64), body["jointParents"].ravel()
    polynomials = body["fleshPolynomials"].astype(np.float64).reshape(len(body["fleshDrivers"]), -1, 6)
    first = len(rest) - len(polynomials)
    for joint, (drivers, polynomial) in enumerate(zip(body["fleshDrivers"].reshape(-1, 2, 2), polynomials), first):
        pairs = tuple(tuple(pair) for pair in drivers if pair[0] >= 0)
        found = FleshJoint("", parents[joint], pairs, rest[joint])
        found.coefficients = polynomial[: found.terms()]
        yield joint, found


def turn_between(one, other):
    """The rotation that takes the way `one` to the way `other`."""
    one, other = one / np.linalg.norm(one), other / np.linalg.norm(other)
    axis = np.cross(one, other)
    return about(axis, np.arctan2(np.linalg.norm(axis), one @ other))


def about(axis, angle):
    """The rotation by `angle` about `axis`, which is any length."""
    x, y, z = axis / max(np.linalg.norm(axis), 1e-12)
    across = np.array([[0.0, -z, y], [z, 0.0, -x], [-y, x, 0.0]])
    return np.eye(3) + np.sin(angle) * across + (1.0 - np.cos(angle)) * across @ across


class Limbs:
    """The turns and places of all joints of a body, posed from their `local` turns with the first joint at `start`."""

    def __init__(self, rest, parents, local, start):
        self.rest, self.parents, self.local, self.start = rest, parents, local, start
        self.place()

    def place(self):
        self.turns, self.places = np.empty_like(self.local), np.empty((len(self.parents), 3))
        for joint, parent in enumerate(self.parents):
            if parent < 0:
                self.turns[joint], self.places[joint] = self.local[joint], self.start
                continue
            self.turns[joint] = self.turns[parent] @ self.local[joint]
            self.places[joint] = self.places[parent] + self.turns[parent] @ (self.rest[joint] - self.rest[parent])

    def turn(self, joint, turn):
        """Gives `joint` the turn `turn` in the world."""
        self.local[joint] = self.turns[self.parents[joint]].T @ turn
        self.place()

    def reach(self, start, hinge, end, goal):
        """Bends and swings a leg as `Animator::reach` does, so that `end` comes to `goal` and stays as turned as it
        is."""
        kept = self.turns[end].copy()
        upper, lower = self.places[hinge] - self.places[start], self.places[end] - self.places[hinge]
        axis = self.turns[hinge] @ [1.0, 0.0, 0.0]
        distance = min(np.linalg.norm(goal - self.places[start]),
                       (np.linalg.norm(upper) + np.linalg.norm(lower)) * LONGEST_REACH)
        along = (upper @ axis) * (lower @ axis)
        ahead, aside = upper @ lower - along, upper @ np.cross(axis, lower)
        wanted = 0.5 * (distance ** 2 - upper @ upper - lower @ lower) - along
        more = about(axis, np.arctan2(aside, ahead) + np.arccos(np.clip(wanted / np.hypot(ahead, aside), -1.0, 1.0)))
        swing = turn_between(upper + more @ lower, goal - self.places[start])
        self.turn(hinge, more @ self.turns[hinge])
        self.turn(start, swing @ self.turns[start])
        self.turn(end, kept)


def pose(body, motion, clip, frame):
    """The turn and the move of each joint of `body` from rest to the frame `frame` of `clip`, its feet planted as
    `Animator` plants them."""
    rest, parents = body["jointTemplate"].astype(np.float64), body["jointParents"].ravel()
    names = bytes(body["joints"].ravel()).decode().strip("\0").split("\n")
    recorded = np.tile([0.0, 0.0, 0.0, 1.0], (len(parents), 1))
    recorded[motion["joints"].ravel()] = motion[f"{clip}Turns"][frame].reshape(-1, 4)
    local = rotations_of(recorded / np.linalg.norm(recorded, axis=1, keepdims=True))
    legs = [[names.index(f"{bone}.{side}") for bone in ("upperleg01", "lowerleg01", "foot")] for side in "LR"]
    long = rest[legs[0][0], 1] - rest[legs[0][2], 1]
    limbs = Limbs(rest, parents, local, rest[0] + motion[f"{clip}Pelvis"][frame] * long)
    for (hip, knee, foot), ankle in zip(legs, motion[f"{clip}Ankles"][frame].reshape(2, 3)):
        limbs.reach(hip, knee, foot, [rest[hip, 0], rest[foot, 1], rest[hip, 2]] + ankle * long)
    turns, moves = limbs.turns, limbs.places - np.einsum("jab,jb->ja", limbs.turns, rest)
    for joint, flesh in flesh_joints(body):
        carried, moved = flesh.posed(turns[None], moves[None])
        turns[joint], moves[joint] = carried[0], moved[0]
    return turns, moves
