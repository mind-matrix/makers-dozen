"""Poses at an obstacle from numbers that a search can change: where the hips are, how the trunk leans, and limbs that
are planted or free. Lengths are in metres on the network's body, angles in degrees; the obstacle is around z = 0."""

import dataclasses

import numpy as np
from scipy.spatial.transform import Rotation

from export_motion import SIDES
from generated import SHOULDER, WORDS
from motion_bricks.network import POSES, Poses
from steps import RATE
from turning import between, part, unit

GRAVITY = 9.8
ACROSS = np.array([1.0, 0.0, 0.0])
BACK = np.array([0.0, 0.0, -1.0])
WRIST_OVER_TOP = 0.045
STRAIGHTEST_ARM, STRAIGHTEST_LEG = 0.995, 0.99
SPINE = {"Spine1": 0.25, "Spine2": 0.55, "Chest": 1.0}
"""How much of the lean of the trunk each joint has."""
NECK = {"Neck1": 0.35, "Neck2": 0.65}
"""How far each joint of the neck goes from how the chest is turned to how the head is."""
EYES = {"LeftEye": (-10.3, -3.8, 0.0), "RightEye": (-10.3, 3.7, 0.0)}
SHOULDER_ROLL = 4.0
THUMB = (6.0, 15.5, -15.3)
FINGERS_BENT, FINGERS_FLAT = -53.0, -8.0
TOES_OUT = 12.0
TOES_FOLLOW = 0.4
"""How much of the pitch of a planted foot its toes have."""
HEAD_YAWS, HEAD_ROLLS = 0.15, 0.35
"""How much the head does of what the body does."""


@dataclasses.dataclass(frozen=True)
class Key:
    """A posture with the `hands` of "LR" and the `foot` planted. `numbers` has for each of its numbers what it is at
    first and by how much it may differ; `falls` is how much of gravity pulls the hips down meanwhile."""

    numbers: dict
    hands: str = ""
    foot: str | None = None
    falls: float = 0.0


def turned(order, degrees):
    return Rotation.from_euler(order, degrees, degrees=True)


def towards(turn, goal, share):
    return turn * part(turn.inv() * goal, share)


class Figure:
    """The body of the network in a posture that is built up joint by joint."""

    def __init__(self, skeleton, numbers, top):
        self.skeleton, self.numbers, self.top = skeleton, numbers, top
        self.turns = {}
        self.places = {"Hips": np.array([numbers["hx"], numbers["hy"] + top, numbers["hz"]])}
        self.misses = 0.0

    def set(self, name, turn):
        """Turns the joint `name`, which goes where its parent has it."""
        self.turns[name] = turn
        if name not in self.places:
            self.places[name] = self.place_of(name)

    def place_of(self, name):
        skeleton = self.skeleton
        joint = skeleton.at(name)
        parent = skeleton.parents[joint]
        above = skeleton.names[parent]
        return self.places[above] + self.turns[above].apply(skeleton.rest[joint] - skeleton.rest[parent])

    def trunk(self):
        numbers = self.numbers
        hips = turned("YXZ", [numbers["yaw"], numbers["pitch"], numbers["roll"]])
        lean = turned("YXZ", [numbers["sy"], numbers["sp"], numbers["sr"]])
        rolls = HEAD_ROLLS * (numbers["roll"] + numbers["sr"])
        head = turned("YXZ", [HEAD_YAWS * numbers["yaw"], numbers["look"], rolls])
        self.set("Hips", hips)
        for name, share in SPINE.items():
            self.set(name, hips * part(lean, share))
        for name, share in NECK.items():
            self.set(name, towards(self.turns["Chest"], head, share))
        self.set("Head", head)
        self.set("Jaw", head)
        for name, angles in EYES.items():
            self.set(name, head * Rotation.from_rotvec(angles, degrees=True))

    def length(self, first, second):
        rest = self.skeleton.rest
        return np.linalg.norm(rest[self.skeleton.at(second)] - rest[self.skeleton.at(first)])

    def bend(self, lengths, start, end, pole, straightest):
        """Which way both bones of a limb from `start` to `end` point when it is bent towards `pole`. It gets no longer
        than `straightest` of its length."""
        first, second = lengths
        way = end - start
        distance = np.linalg.norm(way)
        reached = np.clip(distance, 1.05 * abs(first - second), straightest * (first + second))
        self.misses = max(self.misses, abs(distance - reached))
        way = way / distance
        out = unit(pole - way * (pole @ way))
        along = (reached**2 + first**2 - second**2) / (2.0 * reached)
        upper = way * along + out * np.sqrt(max(first**2 - along**2, 1e-8))
        return unit(upper), unit(way * reached - upper)

    def arm(self, side, planted):
        numbers, word = self.numbers, WORDS[side]
        sign = SIDES[side]
        out, hinge = sign * ACROSS, np.array([0.0, -sign, 0.0])
        about_x, about_y = SHOULDER
        chest = self.turns["Chest"]
        self.set(f"{word}Shoulder", chest * turned("xyz", [about_x, sign * about_y, sign * SHOULDER_ROLL]))
        names = [f"{word}{name}" for name in ("Arm", "ForeArm", "Hand")]
        if planted:
            wrist = [numbers[f"armx{side}"], self.top + WRIST_OVER_TOP, numbers[f"armz{side}"]]
            self.places[names[0]] = shoulder = self.place_of(names[0])
            way = np.array(wrist) - shoulder
            down = np.array([0.0, -1.0, -0.35])
            down = unit(down - unit(way) * (down @ unit(way)))
            pole = Rotation.from_rotvec(unit(way) * np.radians(numbers[f"sw{side}"])).apply(down)
            lengths = [self.length(*pair) for pair in zip(names, names[1:])]
            upper, lower = self.bend(lengths, shoulder, np.array(wrist), pole, STRAIGHTEST_ARM)
            bends = unit(np.cross(upper, lower))
            self.set(names[0], between((out, hinge), (upper, bends)))
            self.set(names[1], between((out, hinge), (lower, bends)))
            yaw = np.radians(numbers[f"hand{side}"])
            fingers = np.array([np.sin(yaw), -0.12, np.cos(yaw)])
            self.set(names[2], between((out, BACK), (fingers, sign * np.array([np.cos(yaw), 0.0, -np.sin(yaw)]))))
        else:
            ahead, aside = np.radians([numbers[f"af{side}"], numbers[f"aa{side}"]])
            upper = [sign * np.sin(aside), -np.cos(aside) * np.cos(ahead), np.cos(aside) * np.sin(ahead)]
            self.set(names[0], chest * between((out, hinge), (np.array(upper), -ACROSS)))
            self.set(names[1], self.turns[names[0]] * Rotation.from_rotvec(hinge * np.radians(numbers[f"ab{side}"])))
            self.set(names[2], self.turns[names[1]])
        hand, mirrored = self.turns[names[2]], np.array([1.0, sign, sign])
        self.set(f"{word}HandThumbEnd", hand * Rotation.from_rotvec(THUMB * mirrored, degrees=True))
        bent = FINGERS_FLAT if planted else FINGERS_BENT
        self.set(f"{word}HandMiddleEnd", hand * Rotation.from_rotvec([0.0, 0.0, sign * bent], degrees=True))

    def leg(self, side, planted):
        numbers, word, hips = self.numbers, WORDS[side], self.turns["Hips"]
        sign = SIDES[side]
        names = [f"{word}{name}" for name in ("Leg", "Shin", "Foot", "ToeBase")]
        if planted:
            self.places[names[0]] = hip = self.place_of(names[0])
            ankle = np.array([numbers["footx"], self.top + numbers["footy"], numbers["footz"]])
            pole = np.array([sign * numbers["knee"], 0.3, 1.0])
            lengths = [self.length(*pair) for pair in zip(names[:2], names[1:3])]
            thigh, shin = self.bend(lengths, hip, ankle, pole, STRAIGHTEST_LEG)
            bends = unit(np.cross(shin, thigh))
            bends = bends * np.sign(bends @ hips.apply(ACROSS))
            for name, end, along in ((names[0], names[1], thigh), (names[1], names[2], shin)):
                self.set(name, between((self.skeleton.along(name, end), ACROSS), (along, bends)))
            self.set(names[2], turned("YX", [sign * TOES_OUT, numbers["footp"]]))
            self.set(names[3], turned("YX", [sign * TOES_OUT, TOES_FOLLOW * numbers["footp"]]))
            return
        aside, ahead, turn, knee, foot = (numbers[f"{side}{letter}"] for letter in "aftkp")
        self.set(names[0], hips * turned("z", sign * aside) * turned("x", -ahead) * turned("y", turn))
        self.set(names[1], self.turns[names[0]] * turned("x", knee))
        self.set(names[2], self.turns[names[1]] * turned("x", foot))
        self.set(names[3], self.turns[names[2]])


def posture(skeleton, key, numbers, top):
    """The matrices of a posture, where its hips are, and by how much a planted hand or foot misses its place."""
    figure = Figure(skeleton, numbers, top)
    figure.trunk()
    for side in SIDES:
        figure.arm(side, side in key.hands)
        figure.leg(side, side == key.foot)
    return np.stack([figure.turns[name].as_matrix() for name in skeleton.names]), figure.places["Hips"], figure.misses


def postures(skeleton, key, numbers, top):
    """Four poses in a row: the hips go on and legs that are free swing on while what is planted stays. Also by how
    much they miss at the most."""
    found = []
    for frame in range(POSES):
        time, now = frame / RATE, dict(numbers)
        now["hy"] += numbers["vy"] * time - 0.5 * GRAVITY * key.falls * time**2
        now["hz"] += numbers["vz"] * time
        for side in SIDES:
            if side != key.foot:
                now[f"{side}f"] += numbers[f"swing{side}"] * time
        found.append(posture(skeleton, key, now, top))
    turns, hips, misses = zip(*found)
    return Poses(np.stack(turns), np.stack(hips)), max(misses)
