"""Motion that a neural network made, on the network's own skeleton and on the creator's rig.

`training/motion_bricks` makes the takes and writes them into `data/motion/generated.mdca`, so that the creator's files
can be made from them without the network. All is in metres on the network's body, which stands facing +z with its arms
out to its sides at rest.
"""

import dataclasses
import json

import numpy as np
from scipy.spatial.transform import Rotation

from export_motion import RELAXED, SIDES
from steps import Steps
from turning import between, part, unit

WHOLE = 32767
WORDS = {"L": "Left", "R": "Right"}
CREDIT = {
    "source": "NVIDIA MotionBricks",
    "take": "generated",
    "licence": "The NVIDIA Open Model Agreement claims no ownership of what the network makes",
    "attribution": "Made with MotionBricks by NVIDIA Corporation",
}
TOE_OVER_FLOOR = 0.05
"""How high the joint of the toes is over the floor when the foot stands."""
HEEL = ((-0.02, -0.055), (0.02, -0.055))
BALL = ((0.0, 0.0), (0.0, 0.07))
"""Points of a sole, across and ahead of the joint of the foot and of that of the toes."""
TRUNK = {
    "root": "Hips",
    "spine04": "Spine1",
    "spine02": "Spine2",
    "spine01": "Chest",
    "neck01": "Neck1",
    "neck03": "Neck2",
    "head": "Head",
}
HALFWAY = {"spine05": ("root", "spine04"), "spine03": ("spine04", "spine02"), "neck02": ("neck01", "neck03")}
"""The creator's joints that turn halfway between two others."""
SHOULDER = (12.0, -5.0)
"""How the network's left shoulder is turned about x and y when the creator's is at rest, in degrees."""
HIPS, FEET = ("lfemur", "rfemur"), ("lfoot", "rfoot")
PLACES = dict(zip((*HIPS, *FEET), ("LeftLeg", "RightLeg", "LeftFoot", "RightFoot")))


@dataclasses.dataclass(frozen=True)
class Skeleton:
    """The joints of the network by `names`, each after its parent, their places at `rest` and the matrices of the
    `axes` by which the network turns them."""

    names: list
    parents: np.ndarray
    rest: np.ndarray
    axes: np.ndarray

    def at(self, name):
        return self.names.index(name)

    def along(self, joint, end):
        """Which way `end` is from `joint` at rest."""
        return unit(self.rest[self.at(end)] - self.rest[self.at(joint)])

    @property
    def leg(self):
        hip, knee, ankle = (self.rest[self.at(f"Left{name}")] for name in ("Leg", "Shin", "Foot"))
        return float(np.linalg.norm(knee - hip) + np.linalg.norm(ankle - knee))

    def places(self, turns, hips):
        """Where the joints are, by frame, when they are turned in the world by the matrices `turns`."""
        places = np.zeros((*turns.shape[:2], 3))
        places[:, 0] = hips
        for joint, parent in enumerate(self.parents):
            if parent >= 0:
                places[:, joint] = places[:, parent] + turns[:, parent] @ (self.rest[joint] - self.rest[parent])
        return places


@dataclasses.dataclass(frozen=True)
class Made:
    """A take: the joints' turns in the world as matrices, where the hips are, and what it is, as `about` tells."""

    about: dict
    turns: np.ndarray
    hips: np.ndarray


def write_made(skeleton, takes, writer):
    """Adds `takes` on `skeleton` to `writer`."""
    writer.add_text("joints", skeleton.names)
    writer.add("parents", np.asarray(skeleton.parents, dtype=np.int16))
    writer.add("rest", skeleton.rest.astype(np.float32))
    writer.add("axes", skeleton.axes.reshape(len(skeleton.names), -1).astype(np.float32))
    turns = np.concatenate([take.turns for take in takes])
    quaternions = Rotation.from_matrix(turns.reshape(-1, 3, 3)).as_quat().reshape(len(turns), -1)
    writer.add("turns", np.round(quaternions * WHOLE).astype(np.int16), 1 / WHOLE)
    writer.add("hips", np.concatenate([take.hips for take in takes]).astype(np.float32))
    writer.add_text("takes", [json.dumps(take.about | {"frames": len(take.hips)}) for take in takes])


def read_made(arrays):
    """The skeleton and the takes of a file with `arrays`."""
    lines = {name: bytes(arrays[name].ravel()).decode().split("\n") for name in ("joints", "takes")}
    rest, axes = (arrays[name].astype(float) for name in ("rest", "axes"))
    skeleton = Skeleton(lines["joints"], arrays["parents"][:, 0].astype(int), rest, axes.reshape(-1, 3, 3))
    quaternions = arrays["turns"].reshape(-1, 4)
    turns = Rotation.from_quat(quaternions).as_matrix().reshape(len(arrays["turns"]), -1, 3, 3)
    takes, first = [], 0
    for line in lines["takes"]:
        about = json.loads(line)
        end = first + about.pop("frames")
        takes.append(Made(about, turns[first:end], arrays["hips"][first:end].astype(float)))
        first = end
    return skeleton, takes


class RigMap:
    """Brings poses of `skeleton` onto the rig of `retargeter`."""

    def __init__(self, retargeter, skeleton):
        self.retargeter, self.skeleton = retargeter, skeleton
        self.limbs = {side: self._limbs(side) for side in SIDES}
        toes = {side: skeleton.along(f"{WORDS[side]}Foot", f"{WORDS[side]}ToeBase") for side in SIDES}
        self.ahead = {side: Rotation.from_euler("y", -np.arctan2(toe[0], toe[2])) for side, toe in toes.items()}

    def _limbs(self, side):
        """By joint of the network what its turns are to be followed by, to turn the creator's joint."""
        skeleton, word = self.skeleton, WORDS[side]
        sign = SIDES[side]
        across, back = np.array([1.0, 0.0, 0.0]), np.array([0.0, 0.0, -1.0])
        out, down = sign * across, np.array([0.0, -sign, 0.0])
        frames = (*self.retargeter.arm[side], *self.retargeter.leg[side])
        own = dict(zip(("Arm", "ForeArm", "Hand", "Leg", "Shin"), frames))
        made = {
            "Arm": (out, down),
            "ForeArm": (out, back),
            "Hand": (skeleton.along(f"{word}Hand", f"{word}HandMiddleEnd"), back),
            "Leg": (skeleton.along(f"{word}Leg", f"{word}Shin"), across),
            "Shin": (skeleton.along(f"{word}Shin", f"{word}Foot"), across),
        }
        return {name: between(own[name], made[name]) for name in made}

    def turns(self, pose):
        """The creator's joints' turns in the world by name, for a `pose` of matrices."""
        skeleton, retargeter = self.skeleton, self.retargeter
        made = {name: Rotation.from_matrix(turn) for name, turn in zip(skeleton.names, pose)}
        turns = {name: made[joint] for name, joint in TRUNK.items()}
        for name, (first, second) in HALFWAY.items():
            turns[name] = turns[first] * part(turns[first].inv() * turns[second], 0.5)
        for side, limbs in self.limbs.items():
            word = WORDS[side]
            limb = {name: made[word + name] * turn for name, turn in limbs.items()}
            about_x, about_y = SHOULDER
            at_rest = Rotation.from_euler("xy", [about_x, about_y * SIDES[side]], degrees=True)
            shoulder = made[f"{word}Shoulder"] * at_rest.inv()
            fingers = retargeter.hands[RELAXED]
            retargeter.set_arm(turns, side, limb["Arm"], limb["ForeArm"], limb["Hand"], fingers, shoulder)
            retargeter.set_thigh(turns, side, limb["Leg"])
            turns[f"lowerleg01.{side}"] = limb["Shin"]
            level = self.ahead[side] * retargeter.leg[side][2]
            turns[f"foot.{side}"] = made[f"{word}Foot"] * level
            turns |= {f"toe{toe}-1.{side}": made[f"{word}ToeBase"] * level for toe in range(1, 6)}
        return {name: turn for name, turn in turns.items() if name in retargeter.names}


def soles_of(skeleton, turns, places):
    """How high the lowest point of each sole is, frame by frame."""
    floor = skeleton.rest[skeleton.at("LeftToeBase")][1] - TOE_OVER_FLOOR
    soles = []
    for word in WORDS.values():
        heights = []
        for name, points in (("Foot", HEEL), ("ToeBase", BALL)):
            joint = skeleton.at(word + name)
            down = floor - skeleton.rest[joint][1]
            heights += [places[:, joint, 1] + turns[:, joint, 1] @ [across, down, ahead] for across, ahead in points]
        soles.append(np.min(heights, axis=0))
    return np.stack(soles, axis=1)


class MadeTake:
    """A take of the network as `roaming.roam` reads it. `stands` tells frame by frame whether each foot does; one that
    stands on something is as high over the ground as `risen` says."""

    head_level = None
    credit = CREDIT

    def __init__(self, rig_map, turns, hips, stands, risen=None):
        skeleton = rig_map.skeleton
        self.map, self.poses, self.leg = rig_map, turns, skeleton.leg
        self.places = skeleton.places(turns, hips)
        self.turns = [Rotation.from_matrix(turns[:, 0])]
        self.soles = soles_of(skeleton, turns, self.places)
        self.steps = {}
        for index, (side, word) in enumerate(WORDS.items()):
            toes, ankle = (self.places[:, skeleton.at(word + name)] for name in ("ToeBase", "Foot"))
            step = Steps(toes, ankle, self.soles[:, index], self.leg, stands[:, index])
            if risen is not None:
                heights = np.where(stands[:, index], risen[:, index], self.soles[:, index])
                step.clearance = np.maximum(heights, 0.0) / self.leg
            self.steps[side] = step

    def place(self, name):
        return self.places[:, self.map.skeleton.at(PLACES[name])]

    def pose(self, retargeter, moment, clip):
        return self.map.turns(self.poses[moment])
