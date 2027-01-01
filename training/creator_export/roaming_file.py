"""The file `roaming.mdca`: the motion of a character that a player steers.

It is made of parts. One with a tag is searched for the moment that goes on best; one with an action is performed from
its start to its end.
"""

import dataclasses
import json

import numpy as np

from roamed import Roamed
from steps import RATE

SIDES = ("L", "R")
TAGS = ("go", "crouch")
TOES = tuple(f"toe{toe}-1" for toe in range(1, 6))
WHOLE = 32767
LEFT_OUT = ("finger", "eye", "lid", "jaw")
"""How the names of the joints begin that the character moves by itself while it goes about."""


@dataclasses.dataclass(frozen=True)
class Hold:
    """A hand on an obstacle from the frame `first` to `last`: where the palm is, across to the left and beyond the
    front of the obstacle, and the wrist's place from there and its quaternion. Lengths are in leg lengths."""

    first: int
    last: int
    across: float
    beyond: float
    wrist: np.ndarray
    turn: np.ndarray

    def row(self, start):
        """Its numbers in a file in which the action begins at the frame `start`."""
        return [start + self.first, start + self.last, self.across, self.beyond, *self.wrist, *self.turn]


@dataclasses.dataclass(frozen=True)
class Landmarks:
    """What an action needs besides its motion: the frames where it leaves the ground, lands, stands and ends, how high
    its soles get and, for one at an obstacle, how far ahead that is where the character leaves the ground, its holds,
    how deep the obstacle may be that its feet leave room for and how high the one is that it was made at."""

    frames: tuple
    soles: float
    front: float = 0.0
    holds: tuple = (None, None)
    room: float = 0.0
    height: float = 0.0


@dataclasses.dataclass(frozen=True)
class Part:
    """The motion that developers find by `name`, either with a tag or with an action and its landmarks."""

    name: str
    motion: Roamed
    tag: str | None = None
    loops: bool = False
    action: str | None = None
    marks: Landmarks | None = None

    @property
    def bits(self):
        return 0 if self.tag is None else 1 << TAGS.index(self.tag)


def turning_joints(names, rotations):
    """The joints that turn, in groups that turn alike: the toes of a foot do."""
    moving = np.abs(rotations[..., :3]).max(axis=(0, 2)) > 1e-3
    groups = []
    for joint in np.nonzero(moving)[0]:
        base, _, side = names[joint].partition(".")
        if base.startswith(LEFT_OUT) or base in TOES[1:]:
            continue
        groups.append([names.index(f"{toe}.{side}") for toe in TOES] if base == TOES[0] else [int(joint)])
    return groups


def upright(rotations):
    """The same rotations by quaternions whose last number, which is left out of the file, is positive."""
    return rotations * np.where(rotations[..., 3:] < 0.0, -1.0, 1.0)


def write_roaming(parts, credits, names, writer):
    """Adds `parts`, on a rig whose joints have `names`, and the `credits` of their sources to `writer`."""
    firsts = np.cumsum([0] + [len(part.motion) for part in parts])
    whole = Roamed(
        *(np.concatenate([getattr(part.motion, field.name) for part in parts]) for field in dataclasses.fields(Roamed))
    )
    groups = turning_joints(names, whole.rotations)
    turns = upright(whole.rotations[:, [group[0] for group in groups]])[..., :3]
    writer.add("rate", np.array([RATE], dtype=np.float32))
    rows = [[index, joint] for index, group in enumerate(groups) for joint in group]
    writer.add("turnGroups", np.array(rows, dtype=np.uint16))
    writer.add("turns", np.round(turns.reshape(len(whole), -1) * WHOLE).astype(np.int16), 1 / WHOLE)
    writer.add_quantized("pelvis", whole.pelvis)
    writer.add_quantized("ankles", whole.ankles)
    writer.add_quantized("travel", whole.travel)
    writer.add("efforts", np.round(np.clip(whole.efforts, 0.0, 1.0) * 255).astype(np.uint8), 1 / 255)
    rows = [[first, len(part.motion), part.bits, part.loops] for part, first in zip(parts, firsts)]
    writer.add("stretches", np.array(rows, dtype=np.uint32))
    writer.add_text("names", [part.name for part in parts])
    writer.add_text("tags", TAGS)
    actions = [(part, int(first)) for part, first in zip(parts, firsts) if part.action]
    writer.add_text("actions", [part.action for part, _ in actions])
    frames = [[first, *(first + frame for frame in part.marks.frames)] for part, first in actions]
    writer.add("actionFrames", np.array(frames, dtype=np.uint32).reshape(-1, 5))
    sizes = [(part.marks.soles, part.marks.front, part.marks.room, part.marks.height) for part, _ in actions]
    writer.add("actionSizes", np.array(sizes, dtype=np.float32).reshape(-1, 4))
    holds = [hold.row(first) if hold else [0.0] * 11 for part, first in actions for hold in part.marks.holds]
    writer.add("actionHolds", np.array(holds, dtype=np.float32).reshape(-1, 11))
    writer.add_text("takes", sorted({json.dumps(credit, sort_keys=True) for credit in credits if credit}))


def read_roaming(arrays, names):
    """The parts and the credits of a file with `arrays`, on a rig whose joints have `names`."""
    lines = {name: bytes(arrays[name].ravel()).decode().split("\n") for name in ("names", "actions", "takes")}
    count = len(arrays["pelvis"])
    rotations = np.tile([0.0, 0.0, 0.0, 1.0], (count, len(names), 1))
    turns = arrays["turns"].reshape(count, -1, 3)
    whole = np.sqrt(np.maximum(1.0 - (turns**2).sum(axis=2, keepdims=True), 0.0))
    for group, joint in arrays["turnGroups"].astype(int):
        rotations[:, joint] = np.concatenate([turns[:, group], whole[:, group]], axis=1)
    motion = Roamed(rotations, *(arrays[name] for name in ("pelvis", "ankles", "travel", "efforts")))
    holds = arrays["actionHolds"].reshape(-1, len(SIDES), 11).astype(float)
    acts = {}
    for index, frames in enumerate(arrays["actionFrames"].astype(int)):
        first = int(frames[0])
        held = (
            Hold(int(row[0]) - first, int(row[1]) - first, row[2], row[3], row[4:7], row[7:]) if row[1] else None
            for row in holds[index]
        )
        soles, front, room, height = arrays["actionSizes"][index].astype(float)
        marks = Landmarks(tuple(int(frame) - first for frame in frames[1:]), soles, front, tuple(held), room, height)
        acts[first] = lines["actions"][index], marks
    parts = []
    for name, (first, frames, bits, loops) in zip(lines["names"], arrays["stretches"].astype(int)):
        action, marks = acts.get(first, (None, None))
        tag = next((tag for bit, tag in enumerate(TAGS) if bits >> bit & 1), None)
        parts.append(Part(name, motion.cut(first, first + frames), tag, bool(loops), action, marks))
    return parts, [json.loads(line) for line in lines["takes"] if line]
