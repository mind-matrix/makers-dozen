"""What recorded actions are understood by: when each foot stands."""

import dataclasses

import numpy as np
from scipy.spatial.transform import Rotation, Slerp

from steps import RATE

ARMS = ("clavicle", "shoulder", "upperarm", "lowerarm", "wrist")
"""What the names of the joints of the arms begin with."""
TOES_AHEAD = 0.23
HEEL_BEHIND = 0.07
"""How far a foot that stands reaches from its ankle, in leg lengths."""


@dataclasses.dataclass(frozen=True)
class Stance:
    """The frames from `first` to before `end` in which the foot on `side`, 0 for the left one, stands."""

    side: int
    first: int
    end: int


def stances(stands):
    """The stances of both feet in the order in which they begin. `stands` tells frame by frame whether each foot
    does."""
    found = []
    for side in range(2):
        edges = np.flatnonzero(np.diff(np.concatenate([[0], np.asarray(stands)[:, side].astype(int), [0]])))
        found += [Stance(side, int(first), int(end)) for first, end in zip(edges[::2], edges[1::2])]
    return sorted(found, key=lambda stance: stance.first)


def footfalls(all_stances, leaves):
    """When a foot comes down, leaves the ground at `leaves`, and when the other one comes down next and leaves it."""
    first = next(stance for stance in all_stances if stance.end == leaves)
    second = next(stance for stance in all_stances if stance.side != first.side and stance.first >= leaves)
    return first.side, np.array([first.first, first.end, second.first, second.end], dtype=float)


def calmed(motion, stands, leaves, stride, runs, names, share):
    """`motion`, a leap off one foot onto the other that leaves the ground at `leaves`, with arms that do as much as
    `share` says what they do at the same step of `stride`. `stands` and `runs` tell for both, frame by frame, whether
    each foot stands."""
    side, falls = footfalls(stances(stands), leaves)
    steps = [
        footfalls(stances(runs), stance.end)[1]
        for stance in stances(runs)
        if stance.side == side and any(other.side != side and other.first >= stance.end for other in stances(runs))
    ]
    step = max(steps, key=lambda each: min(each[0], len(stride) - each[-1]))
    frames = np.arange(len(motion), dtype=float)
    at = np.interp(frames, falls, step) + np.minimum(frames - falls[0], 0.0) + np.maximum(frames - falls[-1], 0.0)
    at = np.clip(at, 0.0, len(stride) - 1.0)
    rotations = motion.rotations.copy()
    for joint, name in enumerate(names):
        if name.startswith(ARMS):
            calm = Slerp(np.arange(len(stride)), Rotation.from_quat(stride.rotations[:, joint]))(at)
            own = Rotation.from_quat(rotations[:, joint])
            rotations[:, joint] = (own * Rotation.from_rotvec((own.inv() * calm).as_rotvec() * share)).as_quat()
    return dataclasses.replace(motion, rotations=rotations)


def settled(motion, names, start, end):
    """`motion` with arms that go from how they are at `start` straight to how they are at `end`, in seconds."""
    first, last = (int(round(time * RATE)) for time in (start, end))
    share = np.linspace(0.0, 1.0, last - first + 1)
    share = share * share * (3.0 - 2.0 * share)
    rotations = motion.rotations.copy()
    for joint, name in enumerate(names):
        if name.startswith(ARMS):
            ends = Rotation.from_quat(rotations[[first, last], joint])
            rotations[first : last + 1, joint] = Slerp([0.0, 1.0], ends)(share).as_quat()
    return dataclasses.replace(motion, rotations=rotations)


@dataclasses.dataclass(frozen=True)
class StepOver:
    """Somebody steps over something, one foot after the other. Lengths are in leg lengths."""

    leaves: int
    touches: int
    """The frames in which the first foot leaves the ground and in which it is down again."""
    stands: int
    """The frame in which the other foot is down too."""
    front: float
    room: float
    """How far from where the character is when the first foot leaves the feet make room for something, and how deep
    that may be."""
    height: float
    """How high both feet are over the middle of that room."""


def step_over(motion, stands):
    """How somebody steps over something in `motion`, where each foot goes the highest."""
    path = np.concatenate([[0.0], np.cumsum(motion.travel[:-1, 2])]) / RATE
    ahead, soles = motion.ankles[:, [2, 5]] + path[:, None], motion.ankles[:, [1, 4]]
    tops = np.argmax(soles, axis=0)
    side = int(np.argmin(tops))
    top = tops[side]
    own = [stance for stance in stances(stands) if stance.side == side]
    others = [stance for stance in stances(stands) if stance.side != side]
    leaves = max(stance.end for stance in own if stance.end <= top)
    touches = min(stance.first for stance in own if stance.first > top)
    follows = min(stance.first for stance in others if stance.first > touches)
    front, back = ahead[top, 1 - side] + TOES_AHEAD, ahead[touches, side] - HEEL_BEHIND
    span = slice(leaves, follows + 1)
    over = [np.interp(0.5 * (front + back), ahead[span, foot], soles[span, foot]) for foot in range(2)]
    return StepOver(leaves, touches, follows, front - path[leaves], back - front, min(over))
