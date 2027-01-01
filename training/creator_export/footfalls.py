"""What recorded actions are understood by: when each foot stands."""

import dataclasses

import numpy as np

from steps import RATE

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
