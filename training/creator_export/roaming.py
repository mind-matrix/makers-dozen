"""Motion of someone who goes about freely, as a character that a player steers needs it.

What a take has in world space is seen here from a character that goes along on the ground: its place follows the hips
and its heading the pelvis, both evened out, so that what a stride sways stays in the pose.
"""

import dataclasses

import numpy as np
from scipy.ndimage import gaussian_filter1d

from effort import efforts
from export_motion import SIDES, Legs, close_loop
from roamed import (
    HEADING_SPREAD,
    LEVEL,
    PATH_SPREAD,
    Roamed,
    about_up,
    continued,
    evened,
    headings,
    in_the_world,
    seen,
    travel_of,
)
from steps import RATE

POSE_SPREAD = 0.7
"""Over how many frames the pose is."""
STANDS_FOR = 6
"""How many frames at its end someone who got up has stood."""
ALIKE_TURN = 0.6
"""How much the turns of joints and all speeds count against places when two moments are compared."""
ALIKE_SPEED = 0.12


@dataclasses.dataclass(frozen=True)
class Styled:
    """What the retargeter asks a clip for."""

    hands: str = "relaxed"
    arms_in: float = 0.0


def path_of(take, rises=False):
    """Where the character of `take` is on the ground at every moment, and which way it faces. One that `rises` from
    lying on the ground faces the way it does in the end all the time."""
    hips = 0.5 * (take.place("lfemur") + take.place("rfemur"))
    heading = headings(take.turns[0])
    if rises:
        heading = np.full(len(heading), heading[-STANDS_FOR:].mean())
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


def roam(retargeter, take, muscles, clip=Styled(), rises=False):
    """The whole `take` as `Roamed`, in which someone goes about or, if it `rises`, gets up from the ground."""
    legs = Legs(retargeter)
    hips, path, heading = path_of(take, rises)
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
    path = path / take.leg
    rig = retargeter.names, retargeter.parents, np.array([retargeter.at(name) for name in retargeter.names])
    tense = efforts(in_the_world(rig, rotations, pelvis, ankles, path, heading), muscles)
    travel = travel_of(back, path, heading)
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
