"""Poses all over the range of the joints that flesh bends at, and the rig in each of them."""

import dataclasses

import numpy as np
from scipy.stats import qmc

SPINE = {"spine05": 0.15, "spine04": 0.25, "spine03": 0.25, "spine02": 0.2, "spine01": 0.15}
"""How much of the back's bend each of its joints takes."""


def turned_by(axis, degrees):
    """The rotation matrix that turns about `axis`."""
    x, y, z = np.asarray(axis, float) / np.linalg.norm(axis)
    skew = np.array([[0.0, -z, y], [z, 0.0, -x], [-y, x, 0.0]])
    angle = np.radians(degrees)
    return np.eye(3) + np.sin(angle) * skew + (1.0 - np.cos(angle)) * skew @ skew


def onto(source, target):
    """The shortest turn from one direction to another."""
    source, target = source / np.linalg.norm(source), target / np.linalg.norm(target)
    axis = np.cross(source, target)
    if np.linalg.norm(axis) < 1e-9:
        return np.eye(3)
    return turned_by(axis, np.degrees(np.arctan2(np.linalg.norm(axis), source @ target)))


@dataclasses.dataclass(frozen=True)
class SidePose:
    """How one arm and one leg are held, in degrees: how far the arm is from hanging down, how far to the front of the
    body's side that is, how far the arm is turned about itself, and so on."""

    arm_lift: float
    arm_front: float
    arm_twist: float
    elbow: float
    hand_twist: float
    hip_front: float
    hip_out: float
    hip_twist: float
    knee: float


def side_pose(shares):
    """The pose that nine shares from 0 to 1 of the range of each angle stand for."""
    lift = np.interp(shares[0], [0.0, 0.35, 0.75, 1.0], [3, 35, 95, 165])
    behind, across = (-45, 110) if lift < 70 else (-10, 110 if lift < 100 else 70)
    return SidePose(
        arm_lift=lift,
        arm_front=np.interp(shares[1], [0.0, 0.2, 0.8, 1.0], [behind, 0, 85, across]),
        arm_twist=np.interp(shares[2], [0.0, 1.0], [-55, 55]),
        elbow=np.interp(shares[3], [0.0, 0.3, 1.0], [2, 25, 140]),
        hand_twist=np.interp(shares[4], [0.0, 1.0], [-70, 70]),
        hip_front=np.interp(shares[5], [0.0, 0.3, 1.0], [-22, 5, 105]),
        hip_out=np.interp(shares[6], [0.0, 0.3, 1.0], [-6, 5, 38]),
        hip_twist=np.interp(shares[7], [0.0, 1.0], [-30, 30]),
        knee=np.interp(shares[8], [0.0, 0.35, 1.0], [0, 15, 135]),
    )


def spread_poses(count):
    """`count` poses that cover the ranges evenly: one of either side, and the bend of the back about each axis."""
    for shares in qmc.Halton(21, seed=3).random(count):
        back = [np.interp(share, [0.0, 1.0], ends) for share, ends in zip(shares[18:], ([-20, 40], [-35, 35], [-25, 25]))]
        yield (side_pose(shares[:9]), side_pose(shares[9:18])), back


class Skeleton:
    """The joints of the template body, all unturned at rest."""

    def __init__(self, names, parents, places):
        self.names, self.parents, self.places = names, parents, places

    def index(self, name):
        return self.names.index(name)

    def at(self, name):
        return self.places[self.index(name)]

    def posed(self, sides, back):
        """Where each joint takes points at rest: a turn and then a move."""
        local = {
            name: turned_by([1, 0, 0], back[0] * share) @ turned_by([0, 0, 1], back[2] * share)
            @ turned_by([0, 1, 0], back[1] * share)
            for name, share in SPINE.items()
        }
        for side, held in zip("LR", sides):
            self._hold_arm(local, side, held)
            self._hold_leg(local, side, held)
        turns, places = np.empty((len(self.names), 3, 3)), np.empty((len(self.names), 3))
        for joint, (name, parent) in enumerate(zip(self.names, self.parents)):
            own = local.get(name, np.eye(3))
            if parent < 0:
                turns[joint], places[joint] = own, self.places[joint]
                continue
            turns[joint] = turns[parent] @ own
            places[joint] = places[parent] + turns[parent] @ (self.places[joint] - self.places[parent])
        return turns, places - np.einsum("jab,jb->ja", turns, self.places)

    def _hold_arm(self, local, side, held):
        sign = 1.0 if side == "L" else -1.0
        elbow = self.at(f"lowerarm01.{side}")
        upper, lower = elbow - self.at(f"upperarm01.{side}"), self.at(f"wrist.{side}") - elbow
        rise = 15.0 * np.clip((held.arm_lift - 40.0) / 40.0, -1.0, 2.0)
        clavicle = turned_by([0, 0, 1], sign * rise)
        lift, front = np.radians(held.arm_lift), np.radians(held.arm_front)
        way = np.array([sign * np.sin(lift) * np.cos(front), -np.cos(lift), np.sin(lift) * np.sin(front)])
        twist = turned_by(upper, sign * 0.5 * held.arm_twist)
        hinge = np.cross(upper, lower)
        bent = np.degrees(np.arctan2(np.linalg.norm(hinge), upper @ lower))
        local[f"clavicle.{side}"] = clavicle
        local[f"upperarm01.{side}"] = clavicle.T @ onto(upper, way) @ twist
        local[f"upperarm02.{side}"] = twist
        spins = [turned_by(lower, sign * held.hand_twist * share) for share in (0.15, 0.45, 0.4)]
        local[f"lowerarm01.{side}"] = turned_by(hinge, held.elbow - bent) @ spins[0]
        local[f"lowerarm02.{side}"] = spins[1]
        local[f"wrist.{side}"] = spins[2]

    def _hold_leg(self, local, side, held):
        sign = 1.0 if side == "L" else -1.0
        thigh = self.at(f"lowerleg01.{side}") - self.at(f"upperleg01.{side}")
        twist = turned_by(thigh, sign * 0.5 * held.hip_twist)
        swing = turned_by([0, 0, 1], sign * held.hip_out) @ turned_by([1, 0, 0], -held.hip_front)
        local[f"upperleg01.{side}"] = swing @ twist
        local[f"upperleg02.{side}"] = twist
        local[f"lowerleg01.{side}"] = turned_by([1, 0, 0], held.knee)
