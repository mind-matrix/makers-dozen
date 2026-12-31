"""Someone who gets up from lying on the ground, as a character that has fallen needs it."""

import dataclasses

import numpy as np
from scipy.ndimage import gaussian_filter1d
from scipy.spatial.transform import Rotation

from export_motion import SIDES
from roaming import Styled, roam
from steps import RATE

LEGS_CARRY_FROM = -0.40
LEGS_CARRY_TO = -0.12
"""How far under where they are at rest the hips are, in leg lengths, when the legs begin to carry someone who gets up,
and when they do so alone."""
EVERY = 5
"""Of how many places on the skin one is looked at."""
HEIGHT_SPREAD = 0.07
"""Over how many seconds the height is evened out."""


def is_of_foot(name, side):
    return name.endswith(f".{side}") and name.startswith(("foot", "toe"))


class Bulk:
    """The skin of the creator's body, for how low it gets in a pose."""

    def __init__(self, retargeter, surface, weights):
        self.rest = np.array([retargeter.at(name) for name in retargeter.names])
        self.parents = retargeter.parents
        self.skin, self.weights = surface[::EVERY], weights[::EVERY]
        self.floor = surface[:, 1].min()
        names = list(retargeter.names)
        self.hips = [names.index(f"upperleg01.{side}") for side in SIDES]
        self.ankles = [names.index(f"foot.{side}") for side in SIDES]
        toes = [[index for index, name in enumerate(names) if is_of_foot(name, side)] for side in SIDES]
        self.soles = [self.weights[:, own].sum(axis=1) > 0.5 for own in toes]
        self.leg = self.rest[self.hips[0], 1] - self.rest[self.ankles[0], 1]

    def at(self, rotations):
        """How far over the floor the lowest skin is, and where the ankles are from where their hips are at rest, with
        the height of the soles over the floor along y, while the joints are turned by `rotations` and the first of
        them is where it is at rest."""
        turns, places = [], np.empty_like(self.rest)
        for joint, parent in enumerate(self.parents):
            own = Rotation.from_quat(rotations[joint])
            turns.append(own if parent < 0 else turns[parent] * own)
            start = self.rest[joint]
            places[joint] = start if parent < 0 else places[parent] + turns[parent].apply(start - self.rest[parent])
        matrices = Rotation.concatenate(turns).as_matrix()
        moves = places - np.einsum("jab,jb->ja", matrices, self.rest)
        heights = np.einsum("vj,jb,vb->v", self.weights, matrices[:, 1], self.skin) + self.weights @ moves[:, 1]
        heights -= self.floor
        ankles = places[self.ankles] - self.rest[self.hips]
        ankles[:, 1] = [heights[sole].min() for sole in self.soles]
        return heights.min(), ankles


def rise(retargeter, take, muscles, skin, clip=Styled()):
    """The whole `take`, of someone who gets up from the ground, as `Roamed`. It faces the way it does in the end all
    the time. While its hips are low, the lowest place on the skin, of which `skin` has what `skin_of` returns, is on
    the ground."""
    motion = roam(retargeter, take, muscles, clip, rises=True)
    bulk = Bulk(retargeter, *skin)
    lowest, ankles = zip(*(bulk.at(rotations) for rotations in motion.rotations))
    lying = -np.array(lowest) / bulk.leg
    heights = motion.pelvis[:, 1]
    stands = np.clip((lying - LEGS_CARRY_FROM) / (LEGS_CARRY_TO - LEGS_CARRY_FROM), 0.0, 1.0)
    stands = stands * stands * (3.0 - 2.0 * stands)
    heights = gaussian_filter1d(lying + (heights - lying) * stands, HEIGHT_SPREAD * RATE, mode="nearest")
    pelvis = motion.pelvis.copy()
    pelvis[:, 1] = heights
    own = (np.array(ankles) / bulk.leg + pelvis[:, None]).reshape(-1, 6)
    ankles = own + (motion.ankles - own) * stands[:, None]
    ankles[:, [1, 4]] = np.maximum(ankles[:, [1, 4]], 0.0)
    return dataclasses.replace(motion, pelvis=pelvis, ankles=ankles)
