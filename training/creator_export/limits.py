"""How far the joints of a human body turn.

Every limited joint has a frame: across it the axis it bends about, and along it the bone it carries. A turn away from
rest is then a bend, a twist about the bone and a lean to the side. The limits are those that are measured on people, given
from a body that stands with its arms hanging, in `data/motion/joint_ranges.json`; what the rest pose is bent by already is
taken off.
"""

import dataclasses
import json
import pathlib

import numpy as np
from scipy.spatial.transform import Rotation

FINGERS = range(2, 6)


@dataclasses.dataclass(frozen=True)
class Range:
    """How far a joint goes, in degrees: bent, twisted and leant to the side; for a left one, as a right one mirrors it."""

    bend: tuple
    twist: tuple
    side: tuple


RANGES_FILE = pathlib.Path(__file__).resolve().parents[2] / "data/motion/joint_ranges.json"


def read_ranges(path=RANGES_FILE):
    """The `Range` of every joint in the table at `path`, by name and in its order."""
    table = json.loads(path.read_text(encoding="utf-8"))
    if table.get("formatVersion") != 1:
        raise ValueError(f"{path}: formatVersion must be 1")
    return {name: Range(*(tuple(entry[way]) for way in ("bend", "twist", "side"))) for name, entry in table["joints"].items()}


LIMITS = read_ranges()
SIDED = ("clavicle", "upperarm", "lowerarm", "wrist", "upperleg", "lowerleg", "foot", "finger")
"""The joints there are two of."""


class JointLimits:
    """The limits of the rig `names`, whose joints are at `places` at rest."""

    def __init__(self, names, places):
        self.names, self.places = names, places
        self.joints, frames, least, most = [], [], [], []
        for name, limits in LIMITS.items():
            for side in ("L", "R") if name.startswith(SIDED) else ("",):
                across, along, bent = self._frame(name, side)
                along = along / np.linalg.norm(along)
                across = across - along * (across @ along)
                across /= np.linalg.norm(across)
                self.joints.append(names.index(f"{name}.{side}" if side else name))
                frames.append(np.stack([across, along, np.cross(across, along)], axis=1))
                ranges = np.array([limits.bend, limits.twist, limits.side], dtype=float)
                ranges[0] -= bent
                if side == "R":
                    ranges[1:] = -ranges[1:, ::-1]
                least.append(ranges[:, 0])
                most.append(ranges[:, 1])
        self.frames = Rotation.from_matrix(frames)
        self.least, self.most = np.radians(least), np.radians(most)

    def _at(self, name, side):
        return self.places[self.names.index(f"{name}.{side}" if side else name)]

    def _frame(self, name, side):
        """The axis `name` bends about, the bone it carries, and how far it is bent at rest, in degrees."""
        at = lambda joint: self._at(joint, side)
        sign = -1.0 if side == "R" else 1.0
        if name.startswith(("spine", "neck", "head")):
            return np.array([1.0, 0.0, 0.0]), np.array([0.0, 1.0, 0.0]), 0.0
        if name == "clavicle":
            return np.array([0.0, 0.0, sign]), at("upperarm01") - at("clavicle"), 0.0
        if name.startswith("upperarm"):
            return np.array([-1.0, 0.0, 0.0]), at("lowerarm01") - at("upperarm01"), 0.0
        if name.startswith("lowerarm"):
            upper, lower = at("lowerarm01") - at("upperarm01"), at("wrist") - at("lowerarm01")
            return np.cross(upper, lower), lower, angle(upper, lower) if name == "lowerarm01" else 0.0
        if name.startswith("upperleg"):
            return np.array([-1.0, 0.0, 0.0]), at("lowerleg01") - at("upperleg01"), 0.0
        if name.startswith("lowerleg"):
            upper, lower = at("lowerleg01") - at("upperleg01"), at("foot") - at("lowerleg01")
            bent = np.degrees(np.arctan2(upper[2], -upper[1]) - np.arctan2(lower[2], -lower[1]))
            return np.array([1.0, 0.0, 0.0]), lower, bent if name == "lowerleg01" else 0.0
        if name == "foot":
            return np.array([1.0, 0.0, 0.0]), at("toe2-1") - at("foot"), 0.0
        return self._hand_frame(name, at)

    @staticmethod
    def _hand_frame(name, at):
        hand = at("finger3-1") - at("wrist")
        curls = [np.cross(at(f"finger{f}-2") - at(f"finger{f}-1"), at(f"finger{f}-3") - at(f"finger{f}-2")) for f in FINGERS]
        across = at("finger5-1") - at("finger2-1")
        across = across * np.sign(across @ np.sum(curls, axis=0))
        if name == "wrist":
            return across, hand, 0.0
        finger, joint = name.split("-")
        bones = [at("wrist"), *(at(f"{finger}-{number}") for number in (1, 2, 3))]
        own = bones[int(joint) + 1] - bones[int(joint)] if int(joint) < 3 else bones[3] - bones[2]
        if finger == "finger1":
            return np.cross(bones[2] - bones[1], bones[3] - bones[2]), own, 0.0
        before = {"1": hand, "2": bones[2] - bones[1], "3": bones[3] - bones[2]}[joint]
        flat = lambda bone: bone - across * (bone @ across) / (across @ across)
        bent = np.degrees(np.arctan2(np.cross(flat(before), flat(own)) @ across / np.linalg.norm(across), flat(before) @ flat(own)))
        return across, own, bent

    def ways(self, index, turns):
        """How far the joint `self.joints[index]` is bent, twisted and leant by `turns` from rest, in radians."""
        frame = self.frames[index]
        x, y, z, w = (frame.inv() * turns * frame).as_quat().T
        twist = 2.0 * np.arctan2(y, w)
        twist = (twist + np.pi) % (2.0 * np.pi) - np.pi
        swing = (frame.inv() * turns * frame * Rotation.from_rotvec(np.outer(-twist, [0.0, 1.0, 0.0]))).as_rotvec()
        return np.stack([swing[:, 0], twist, swing[:, 2]], axis=1)

    def turns(self, index, ways):
        """The turns from rest that `ways` returns `ways` for."""
        frame = self.frames[index]
        swing = Rotation.from_rotvec(ways * [1.0, 0.0, 1.0])
        return frame * swing * Rotation.from_rotvec(ways * [0.0, 1.0, 0.0]) * frame.inv()

    def held(self, rotations):
        """`rotations`, each joint's quaternion relative to its parent for every frame, within the limits, and by how much
        each joint had gone beyond them, in degrees."""
        rotations, beyond = rotations.copy(), {}
        for index, joint in enumerate(self.joints):
            ways = self.ways(index, Rotation.from_quat(rotations[:, joint]))
            kept = np.clip(ways, self.least[index], self.most[index])
            beyond[self.names[joint]] = float(np.degrees(np.abs(ways - kept).max()))
            wrong = np.abs(ways - kept).max(axis=1) > 1e-6
            if wrong.any():
                found = self.turns(index, kept[wrong]).as_quat()
                found *= np.where((found * rotations[wrong, joint]).sum(axis=1) < 0, -1.0, 1.0)[:, None]
                rotations[wrong, joint] = found
        return rotations, beyond


def angle(first, second):
    return np.degrees(np.arctan2(np.linalg.norm(np.cross(first, second)), first @ second))
