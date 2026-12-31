"""Motion of someone who goes about freely, as a character that a player steers needs it.

What a take has in world space is seen here from a character that goes along on the ground: its place follows the hips
and its heading the pelvis, both evened out, so that what a stride sways stays in the pose.
"""

import dataclasses

import numpy as np
from scipy.ndimage import gaussian_filter1d
from scipy.spatial.transform import Rotation

from effort import Body, efforts
from export_motion import SIDES, Legs, close_loop
from steps import RATE
from turning import FRONT, UP

PATH_SPREAD = 0.2
"""Over how many seconds the way is evened out, as the standard deviation of a bell curve."""
HEADING_SPREAD = 0.25
POSE_SPREAD = 0.7
"""Over how many frames the pose is."""
LEVEL = [0, 2]
ALIKE_TURN = 0.6
"""How much the turns of joints and all speeds count against places when two moments are compared."""
ALIKE_SPEED = 0.12


@dataclasses.dataclass(frozen=True)
class Styled:
    """What the retargeter asks a clip for."""

    hands: str = "relaxed"
    arms_in: float = 0.0


@dataclasses.dataclass
class Roamed:
    """A stretch of motion on the creator's rig, frame by frame. Lengths are in units of leg lengths.

    `rotations` are each joint's, relative to its parent and the first one's to the character; `pelvis` is where the
    hips are from where they are at rest; `ankles` are the left and right ones along x and z from where each hip is at
    rest, with how high the sole is over the floor along y; `travel` is how fast the character goes on along x and z
    and, along y, turns to the left."""

    rotations: np.ndarray
    pelvis: np.ndarray
    ankles: np.ndarray
    travel: np.ndarray
    efforts: np.ndarray

    def __len__(self):
        return len(self.rotations)

    def cut(self, first, last):
        """The frames from `first` to before `last`."""
        fields = (getattr(self, field.name)[first:last] for field in dataclasses.fields(self))
        return Roamed(*fields)


def evened(track, seconds):
    """`track` without what comes and goes within `seconds`, going on at both ends as it does there."""
    beyond = min(int(np.ceil(4.0 * seconds * RATE)), len(track) - 1)
    longer = np.pad(track, [(beyond, beyond)] + [(0, 0)] * (track.ndim - 1), mode="reflect", reflect_type="odd")
    return gaussian_filter1d(longer, seconds * RATE, axis=0)[beyond : beyond + len(track)]


def about_up(angles):
    return Rotation.from_rotvec(np.outer(angles, UP))


def path_of(take):
    """Where the character of `take` is on the ground at every moment, and which way it faces."""
    hips = 0.5 * (take.place("lfemur") + take.place("rfemur"))
    ahead = take.turns[0].apply(FRONT)
    heading = np.unwrap(np.arctan2(ahead[:, 0], ahead[:, 2]))
    return hips, evened(hips[:, LEVEL], PATH_SPREAD), evened(heading, HEADING_SPREAD)


def pose_from(retargeter, legs, take, clip, moment, back):
    """The turns of the joints at `moment` with the feet set down, seen after the turn `back`; how high the hips are;
    and where the ankles are from where the hips are at rest."""
    turns = {name: back * turn for name, turn in take.pose(retargeter, moment, clip).items()}
    steps = [take.steps[side] for side in SIDES]
    for step, side in zip(steps, SIDES):
        legs.step(turns, side, step, moment)
    clearances = [step.clearance[moment] for step in steps]
    height = legs.height(turns, clearances, [step.on_toes[moment] for step in steps])
    return retargeter.local(turns), height, legs.ankles(turns) / legs.scale


def roam(retargeter, take, muscles, clip=Styled()):
    """The whole `take` as `Roamed`."""
    legs = Legs(retargeter)
    hips, path, heading = path_of(take)
    count = len(path)
    back = about_up(-heading)
    poses = [pose_from(retargeter, legs, take, clip, moment, back[moment]) for moment in range(count)]
    rotations, heights, own = (np.array(part) for part in zip(*poses))
    pelvis = np.zeros((count, 3))
    pelvis[:, LEVEL] = seen(back, hips[:, LEVEL] - path) / take.leg
    pelvis[:, 1] = heights
    own += pelvis[:, None]
    ankles = np.zeros((count, 2, 3))
    for index, side in enumerate(SIDES):
        step = take.steps[side]
        foot = take.place(f"{side.lower()}foot")[:, LEVEL] + step.shift
        placed = seen(back, foot - path) / take.leg
        ankles[:, index, LEVEL] = placed + np.median(own[:, index, LEVEL] - placed, axis=0)[:, None].T
        ankles[:, index, 1] = step.clearance
    held, _ = retargeter.limits.held(continued(rotations))
    rotations = gaussian_filter1d(held, POSE_SPREAD, axis=0, mode="nearest")
    rotations /= np.linalg.norm(rotations, axis=-1, keepdims=True)
    pelvis = gaussian_filter1d(pelvis, POSE_SPREAD, axis=0, mode="nearest")
    travel = np.zeros((count, 3))
    travel[:-1, LEVEL] = seen(back[:-1], np.diff(path, axis=0)) * RATE / take.leg
    travel[:-1, 1] = np.diff(heading) * RATE
    travel[-1] = travel[-2]
    tense = efforts(in_the_world(retargeter, rotations, pelvis, ankles, path / take.leg, heading), muscles)
    return Roamed(rotations, pelvis, ankles.reshape(count, 6), travel, tense)


def looped(motion, shortest, longest):
    """The part of `motion` between two moments `shortest` to `longest` seconds apart that are most alike, changed so
    that the second one is the first one again and left out."""
    shape = np.concatenate(
        [motion.rotations.reshape(len(motion), -1) * ALIKE_TURN, motion.pelvis, motion.ankles], axis=1
    )
    look = np.concatenate([shape, np.gradient(shape, axis=0) * RATE * ALIKE_SPEED, motion.travel * ALIKE_SPEED], axis=1)
    pairs = [
        (float(np.linalg.norm(look[first] - look[last])), first, last)
        for first in range(1, len(look) - 1)
        for last in range(first + int(shortest * RATE), min(first + int(longest * RATE) + 1, len(look) - 1))
    ]
    if not pairs:
        raise ValueError("a stretch is too short for a loop")
    _, first, last = min(pairs)
    part = motion.cut(first, last + 1)
    fields = [getattr(part, field.name).copy() for field in dataclasses.fields(part)]
    close_loop(*fields)
    whole = Roamed(*fields)
    whole.rotations /= np.linalg.norm(whole.rotations, axis=-1, keepdims=True)
    return whole.cut(0, last - first)


def seen(turns, places):
    """`places` on the ground, along x and z, after `turns`."""
    whole = np.stack([places[:, 0], np.zeros(len(places)), places[:, 1]], axis=1)
    return turns.apply(whole)[:, LEVEL]


def continued(rotations):
    """The same rotations by quaternions that do not flip from one frame to the next."""
    rotations = rotations.copy()
    signs = np.cumprod(np.where((rotations[1:] * rotations[:-1]).sum(axis=-1) < 0, -1.0, 1.0), axis=0)
    rotations[1:] *= signs[..., None]
    return rotations


def in_the_world(retargeter, rotations, pelvis, ankles, path, heading):
    """The body that moves about, rather than as its character sees it."""
    rest = np.array([retargeter.at(name) for name in retargeter.names])
    leg = rest[retargeter.names.index("upperleg01.L")][1] - rest[retargeter.names.index("foot.L")][1]
    turns = about_up(heading)
    rotations = rotations.copy()
    rotations[:, 0] = (turns * Rotation.from_quat(rotations[:, 0])).as_quat()
    level = [1.0, 0.0, 1.0]
    whole = turns.apply(pelvis + rest[0] * level / leg) - rest[0] * level / leg
    whole[:, LEVEL] += path
    return Body(retargeter.names, retargeter.parents, rest, rotations, whole, ankles.reshape(-1, 6), 0.0, False)
