"""Vaulting over a wall, made of a recorded leap: whoever leaps puts a hand on the wall and swings the legs past it."""

import dataclasses

import numpy as np
from effort import efforts
from export_motion import SIDES
from moves import SPINE, gently
from neck import NECK
from obstacle_moves import ObstaclePoser, eased
from roamed import in_the_world
from roaming_file import Landmarks
from scipy.spatial.transform import Rotation
from steps import RATE
from turning import part

WALL, DEPTH = 0.95, 0.30
"""How high and how deep the wall is, in metres on the template body, that the leap is made to fit."""
RISES = 0.16
"""How much higher than recorded the body goes over it, in metres."""
PALM_ACROSS, PALM_BEYOND = 0.30, 0.10
"""Where the palm is on the wall, from the middle of the body and from its front, in metres."""
REACHES_AT, LEAVES_AT = 0.48, -0.02
"""How far the character is from the wall when the hand comes down on it and when it leaves it, in metres."""
PITCH, ROLL = 24.0, 13.0
"""How far the chest leans ahead and over the hand, in degrees."""
PELVIS_LEANS, HEAD_LEANS = 0.4, 0.25
"""How much of that the pelvis and the head do."""
ROUNDS = 0.8
"""Over how many frames the arm goes on without a corner where its hand comes down on the wall and leaves it."""
LEGS_OUT, HIPS_OUT = 0.11, 0.04
"""How far the feet and the hips swing away from the hand, in metres."""
LEANS_IN, LEANS_OUT = 0.24, 0.30
"""How many seconds the body takes to lean and to be upright again."""


@dataclasses.dataclass(frozen=True)
class Support:
    """What `ObstaclePoser` has to know of a hand on the wall."""

    holds: dict
    height: float = WALL


class Vaulter:
    """Makes leaps into vaults on the template body."""

    def __init__(self, poser):
        self.poser = poser
        self.obstacles = ObstaclePoser(poser)

    def vaulted(self, leap, side, leaves, lands, last):
        """The `leap`, which leaves the ground with the foot on `side` at `leaves`, as a vault straight ahead with the
        hand on that side on the wall, and its `Landmarks`."""
        poser, times = self.poser, np.arange(len(leap)) / RATE
        gone = np.concatenate([[0.0], np.cumsum(leap.travel[:-1, 2])]) / RATE * poser.leg
        front = gone[leaves] + 0.5 * (gone[lands] - gone[leaves] - DEPTH)
        ahead = front - gone
        reaches, lets_go = (int(np.argmax(ahead < distance)) for distance in (REACHES_AT, LEAVES_AT))
        leaning = eased((times - reaches / RATE) / LEANS_IN + 1.0) * (1.0 - eased((times - lets_go / RATE) / LEANS_OUT))
        support = Support({side: (reaches / RATE, lets_go / RATE, SIDES[side] * PALM_ACROSS, PALM_BEYOND)})
        pelvis = leap.pelvis.copy()
        pelvis[:, 0] -= SIDES[side] * HIPS_OUT * leaning / poser.leg
        flown = np.clip((np.arange(len(leap)) - leaves) / (lands - leaves), 0.0, 1.0)
        rises = RISES * 4.0 * flown * (1.0 - flown)
        stood = []
        for frame, share in enumerate(leaning):
            place = poser.rest[0] + pelvis[frame] * poser.leg + [0.0, rises[frame], -ahead[frame]]
            stood.append((self.leant(leap.rotations[frame], side, share), place))
        self.obstacles.hold_on(support, side, stood, times)
        rotations = np.array([poser.retargeter.local(turns) for turns, _ in stood])
        flips = np.cumprod(np.where((rotations[1:] * rotations[:-1]).sum(axis=2) < 0, -1.0, 1.0), axis=0)
        rotations[1:] *= flips[..., None]
        for name in poser.arm_joints(side):
            joint = poser.names.index(name)
            rotations[:, joint] = gently(Rotation.from_quat(rotations[:, joint]), ROUNDS).as_quat()
        ankles = leap.ankles.copy()
        swings = leaning * np.sqrt(4.0 * flown * (1.0 - flown))
        ankles[:, [0, 3]] -= SIDES[side] * LEGS_OUT * swings[:, None] / poser.leg
        path = np.stack([np.zeros(len(leap)), gone], axis=1) / poser.leg
        rig = poser.names, poser.parents, poser.rest
        body = in_the_world(rig, rotations, pelvis, ankles, path, np.zeros(len(leap)))
        motion = dataclasses.replace(
            leap,
            rotations=rotations,
            pelvis=pelvis,
            ankles=ankles,
            travel=leap.travel * [0.0, 0.0, 1.0],
            efforts=efforts(body, poser.muscles),
        )
        soles = float(np.minimum(ankles[:, 1], ankles[:, 4])[leaves:lands].max())
        holds = tuple(self.obstacles.hold(support, each) for each in SIDES)
        return motion, Landmarks((leaves, lands, lands, last), soles, ahead[leaves] / poser.leg, holds)

    def leant(self, local, side, share):
        """The turns in the world of joints that are turned as `local`, with the chest leaning by its `share`."""
        poser = self.poser
        turns = {}
        for name, parent, turn in zip(poser.names, poser.parents, Rotation.from_quat(local)):
            turns[name] = turns[poser.names[parent]] * turn if parent >= 0 else turn
        over = Rotation.from_euler("XZ", np.array([PITCH, -SIDES[side] * ROLL]) * share, degrees=True)
        leans = {"root": PELVIS_LEANS}
        leans |= {name: PELVIS_LEANS + (1.0 - PELVIS_LEANS) * done for name, done in SPINE.items()}
        leans |= {name: 1.0 + (HEAD_LEANS - 1.0) * done for name, done in NECK.items()}
        found = {}
        for name, parent in zip(poser.names, poser.parents):
            if name in leans:
                found[name] = part(over, leans[name]) * turns[name]
            else:
                above = poser.names[parent]
                found[name] = found[above] * turns[above].inv() * turns[name] if parent >= 0 else turns[name]
        return found
