"""Reads `.clip.json` takes, captured, found or made by the motion model, as the exporter reads captures.

A list of them is a JSON file with one entry a clip:

    {"clips": [{"name": "walk slowly", "take": "walk.clip.json", "kind": "cycle", "gait": "walk", "hands": "relaxed",
        "start": 0.0, "end": 4.0}]}

`take` is relative to the list. Of the rest, `kind` ("once" or "cycle"), `gait`, `hands`, `start` and `end` may be left
out.
"""

import dataclasses
import json
import pathlib

import numpy as np
from scipy.interpolate import interp1d
from scipy.spatial.transform import Rotation, Slerp

from neck import level_head, set_neck
from steps import RATE, Steps
from turning import FRONT, UP, average, shortest, unit

FORMAT = 1
HINGES = {"lfemur": "upperleg01.L", "rfemur": "upperleg01.R", "lfoot": "foot.L", "rfoot": "foot.R"}
"""The canonical joints that are where the captures' parts of these names begin."""
LIMBS = {
    "upperleg01": "lowerleg01", "lowerleg01": "foot", "foot": "toe2-1", "upperarm01": "lowerarm01", "lowerarm01":
    "wrist",
}  # fmt: skip
"""The joints whose bones have a direction in both bodies, and where those bones end."""
STRAIGHT = ("root", "spine05", "spine04", "spine03", "spine02", "spine01", "neck01", "neck02", "head")
TRUNK = {"root": 0.0, "spine05": 0.2, "spine04": 0.4, "spine03": 0.6, "spine02": 0.8, "spine01": 1.0}
"""How much of a bend of the trunk each of its bones has taken part in."""
KINDS = ("once", "cycle")
SOLES = ((0.0, -0.050), (0.0, 0.130))
TOE_TIP = 0.055
LONGEST_NAME = 24


class TakeError(ValueError):
    """A take the exporter cannot use, and why."""


@dataclasses.dataclass(frozen=True)
class Listed:
    """An entry of a list of takes."""

    name: str
    path: pathlib.Path
    kind: str = "once"
    gait: str = "walk"
    hands: str = "relaxed"
    start: float = 0.0
    end: float | None = None


def read_list(path):
    """The entries of the list of takes at `path`."""
    path = pathlib.Path(path)
    entries = []
    for entry in json.loads(path.read_text(encoding="utf-8"))["clips"]:
        entry = dict(entry)
        entries.append(Listed(path=path.parent / entry.pop("take"), **entry))
        name, kind = entries[-1].name, entries[-1].kind
        if kind not in KINDS:
            raise TakeError(f"{path}: {name} is of the unknown kind {kind}")
        if not name.isascii() or len(name) > LONGEST_NAME:
            raise TakeError(f"{path}: {name} is not a name of at most {LONGEST_NAME} ASCII letters")
    return entries


class ClipTake:
    """The motion of a `.clip.json` on the canonical skeleton, facing forwards on level ground: x to the left, y up.

    Its joints are those of the creator's rig, so it is followed joint by joint. `credit` holds its source, take,
    licence, attribution and terms."""

    head_level = None

    def __init__(self, path, start=0.0, end=None):
        data = json.loads(pathlib.Path(path).read_text(encoding="utf-8"))
        if data.get("formatVersion") != FORMAT:
            raise TakeError(f"{path}: not a clip of version {FORMAT}")
        self.credit = data["provenance"]
        bones = data["bones"]
        self.names = [bone["name"] for bone in bones]
        self.parents = [bone["parent"] for bone in bones]
        offsets = np.array([bone["restTranslation"] for bone in bones])
        rests = self._down([Rotation.from_quat(bone["restRotation"]) for bone in bones])
        self.rest_places = np.zeros_like(offsets)
        for bone, parent in enumerate(self.parents):
            if parent >= 0:
                self.rest_places[bone] = self.rest_places[parent] + rests[parent].apply(offsets[bone])
        self.ground = data["bones"][0]["restTranslation"][1]
        roots, turns = self._at_rate(data, start, end)
        world = self._down(turns)
        self.places = np.zeros((len(roots), len(bones), 3))
        self.places[:, 0] = roots
        for bone, parent in enumerate(self.parents):
            if parent >= 0:
                self.places[:, bone] = self.places[:, parent] + world[parent].apply(offsets[bone])
        self.turns = [turn * rest.inv() for turn, rest in zip(world, rests)]
        self.leg = sum(np.linalg.norm(offsets[self.names.index(name)]) for name in ("lowerleg01.L", "foot.L"))
        self.steps = {side: self._steps(side) for side in "LR"}

    def _down(self, turns):
        """World turns from those relative to each bone's parent."""
        world = []
        for bone, parent in enumerate(self.parents):
            world.append(turns[bone] if parent < 0 else world[parent] * turns[bone])
        return world

    def _at_rate(self, data, start, end):
        """The root's places and every bone's turns at the exporter's rate, and when the feet touch the ground."""
        times = np.arange(len(data["rootPositions"])) * data["frameSeconds"]
        end = times[-1] if end is None else min(end, times[-1])
        wanted = start + np.arange(int(np.floor((end - start) * RATE + 1e-6)) + 1) / RATE
        if len(wanted) < 2:
            raise TakeError("the take ends before it starts")
        wanted = np.minimum(wanted, times[-1])
        quaternions = np.array(data["rotations"]).reshape(len(times), len(self.names), 4)
        touching = np.array(data["contacts"], dtype=float)
        self.touching = interp1d(times, touching, axis=0, kind="nearest")(wanted) > 0.5
        turns = [Slerp(times, Rotation.from_quat(quaternions[:, bone]))(wanted) for bone in range(len(self.names))]
        return interp1d(times, np.array(data["rootPositions"]), axis=0)(wanted), turns

    def _steps(self, side):
        ankle, toe = (self.names.index(f"{name}.{side}") for name in ("foot", "toe2-1"))
        height = lambda joint: self.rest_places[joint][1] + self.ground
        soles = [[x, -height(ankle), z] for x, z in SOLES]
        points = [self.places[:, ankle] + self.turns[ankle].apply(sole) for sole in soles]
        points.append(self.places[:, toe] + self.turns[toe].apply([0.0, -height(toe), TOE_TIP]))
        stands = self.touching[:, :2] if side == "L" else self.touching[:, 2:]
        lowest = np.min([point[:, 1] for point in points], axis=0)
        return Steps(self.places[:, toe], self.places[:, ankle], lowest, self.leg, stands.any(axis=1))

    def face_forwards(self, whole):
        """Turns the take so that it faces forwards at its start or, if `whole`, on average."""
        ahead = self.turns[0].apply(FRONT)
        ahead = ahead.mean(axis=0) if whole else ahead[0]
        turn = Rotation.from_euler("y", -np.arctan2(ahead[0], ahead[2]))
        self.places = turn.apply(self.places.reshape(-1, 3)).reshape(self.places.shape)
        self.turns = [turn * turns for turns in self.turns]
        self.steps = {side: self._steps(side) for side in "LR"}
        return self

    def straighten(self, degrees):
        """Bends the trunk back by `degrees` between the hips and the chest, along with all that it carries."""
        aside = self._faces().apply([1.0, 0.0, 0.0])
        for bone in range(len(self.names)):
            back = Rotation.from_rotvec(-np.radians(degrees) * self._share_of_trunk(bone) * aside)
            self.turns[bone] = back * self.turns[bone]
        return self

    def _faces(self):
        """The turn about the vertical to where the person faces, at every moment."""
        ahead = self.turns[0].apply(FRONT)
        return Rotation.from_rotvec(np.outer(np.arctan2(ahead[:, 0], ahead[:, 2]), UP))

    def _share_of_trunk(self, bone):
        """How much of the trunk is below a bone or what carries it, from 0 at the hips and legs to 1 from the chest."""
        while self.names[bone] not in TRUNK:
            bone = self.parents[bone]
        return TRUNK[self.names[bone]]

    def look_ahead(self):
        """Has the person look the way it faces on average, whatever was recorded. Only how the head moves from there
        is kept."""
        self.head_level = level_head(self._faces().inv() * self.turns[self.names.index("head")])
        return self

    def place(self, name):
        """Where the joint that a capture calls `name` is at every moment."""
        return self.places[:, self.names.index(HINGES[name])]

    def pose(self, retargeter, moment, clip):
        """Every joint's turn in world space at `moment`, by name."""
        follow = lambda name: self.turns[self.names.index(name)][moment]
        turns = {name: follow(name) for name in STRAIGHT}
        if self.head_level is None:
            turns["neck03"] = average([turns["neck02"], turns["head"]])
        else:
            set_neck(turns, turns["head"] * self.head_level)
        for side in "LR":
            limb = {name: follow(f"{name}.{side}") * self._aligned(retargeter, name, side) for name in LIMBS}
            retargeter.set_thigh(turns, side, limb["upperleg01"])
            turns[f"lowerleg01.{side}"], turns[f"foot.{side}"] = limb["lowerleg01"], limb["foot"]
            hand, shoulder = follow(f"wrist.{side}"), follow(f"clavicle.{side}")
            fingers = retargeter.hands[clip.hands]
            retargeter.set_arm(turns, side, limb["upperarm01"], limb["lowerarm01"], hand, fingers, shoulder)
        return turns

    def _aligned(self, retargeter, name, side):
        """The turn from the direction of a bone in the rig at rest to that in the canonical skeleton at rest."""
        begin, end = f"{name}.{side}", f"{LIMBS[name]}.{side}"
        own = self.rest_places[self.names.index(end)] - self.rest_places[self.names.index(begin)]
        return shortest(unit(retargeter.at(end) - retargeter.at(begin)), unit(own))
